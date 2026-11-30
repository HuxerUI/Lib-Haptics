#include "platform_haptics.h"

#include <huxerui/ios/platform_registry.h>

#import <CoreHaptics/CoreHaptics.h>

#include <cstdint>
#include <utility>

// The Xcode shell links an aggregate archive. Record the framework dependency in this object so it
// survives archiving on both build paths.
asm(".linker_option \"-framework\", \"CoreHaptics\"");

namespace huxerui::haptics::detail {
namespace {

/// A Runtime reuses one engine. Core Haptics handlers return to the UI thread before touching shared state.
class Engine final : public std::enable_shared_from_this<Engine> {
public:
  ~Engine() {
    Release();
  }

  void Start(std::function<void(CHHapticEngine*)> ready, std::function<void()> interrupted) {
    if (!engine_ && !Configure()) {
      ready(nil);
      return;
    }
    interrupted_ = std::move(interrupted);
    if (running_) {
      ready(engine_);
      return;
    }

    // A replacement pulse can use an in-flight engine start. Only the current pulse gets the completion.
    ready_ = std::move(ready);
    if (starting_) {
      return;
    }
    starting_ = true;
    const auto engine = weak_from_this();
    const auto generation = generation_;
    [engine_ startWithCompletionHandler:^(NSError* error) {
      const bool started = error == nil;
      dispatch_async(dispatch_get_main_queue(), ^{
        if (const auto self = engine.lock(); self && self->generation_ == generation) {
          self->OnStarted(started);
        }
      });
    }];
  }

private:
  bool Configure() {
    engine_ = [[CHHapticEngine alloc] initAndReturnError:nil];
    if (!engine_) {
      return false;
    }
    engine_.playsHapticsOnly = YES;
    engine_.autoShutdownEnabled = YES;
    const auto engine = weak_from_this();
    const auto generation = ++generation_;
    void (^invalidate)(void) = ^{
      dispatch_async(dispatch_get_main_queue(), ^{
        if (const auto self = engine.lock(); self && self->generation_ == generation) {
          auto interrupted = std::move(self->interrupted_);
          self->Release();
          if (interrupted) {
            interrupted();
          }
        }
      });
    };
    engine_.stoppedHandler = ^(CHHapticEngineStoppedReason) { invalidate(); };
    engine_.resetHandler = invalidate;
    return true;
  }

  void OnStarted(bool started) {
    auto ready = std::exchange(ready_, {});
    starting_ = false;
    running_ = started;
    if (!started) {
      Release();
    }
    if (ready) {
      ready(engine_);
    }
  }

  void Release() {
    // A handler from this engine may already be queued when it is stopped or reset.
    ++generation_;
    running_ = false;
    starting_ = false;
    ready_ = {};
    interrupted_ = {};
    if (engine_) {
      [engine_ stopWithCompletionHandler:nil];
      engine_ = nil;
    }
  }

  CHHapticEngine* engine_ = nil;
  std::function<void(CHHapticEngine*)> ready_;
  std::function<void()> interrupted_;
  std::uint64_t generation_ = 0;
  bool running_ = false;
  bool starting_ = false;
};

class IosPulse final : public PlatformPulse, public std::enable_shared_from_this<IosPulse> {
public:
  IosPulse(std::shared_ptr<Engine> engine, UIWindow* window) : engine_(std::move(engine)), window_(window) {}

  ~IosPulse() override {
    RemoveObservers();
  }

  void Start(std::chrono::milliseconds duration, PulseCallbacks callbacks) override {
    UIWindow* window = window_;
    UIWindowScene* scene = window.windowScene;
    if (!window || window.hidden || !scene || scene.activationState != UISceneActivationStateForegroundActive) {
      callbacks.submitted(Result::Skipped);
      return;
    }

    // Observe the original scene and window even when another scene keeps the application active.
    const auto pulse = weak_from_this();
    auto interrupted = std::move(callbacks.interrupted);
    void (^interrupt)(NSNotification*) = ^(NSNotification*) {
      if (const auto self = pulse.lock()) {
        interrupted();
      }
    };
    NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
    deactivated_ = [center addObserverForName:UISceneWillDeactivateNotification object:scene
                                       queue:nil usingBlock:interrupt];
    disconnected_ = [center addObserverForName:UISceneDidDisconnectNotification object:scene
                                        queue:nil usingBlock:interrupt];
    hidden_ = [center addObserverForName:UIWindowDidBecomeHiddenNotification object:window
                                  queue:nil usingBlock:interrupt];

    engine_->Start([pulse, duration, callbacks = std::move(callbacks)](CHHapticEngine* engine) {
      if (const auto self = pulse.lock()) {
        self->Submit(engine, duration, callbacks);
      }
    }, std::move(interrupted));
  }

  void Stop() noexcept override {
    RemoveObservers();
    if (player_) {
      [player_ stopAtTime:CHHapticTimeImmediate error:nil];
      player_ = nil;
    }
  }

private:
  void Submit(CHHapticEngine* engine, std::chrono::milliseconds duration, const PulseCallbacks& callbacks) {
    UIWindow* window = window_;
    UIWindowScene* scene = window.windowScene;
    if (!callbacks.can_submit() || !window || window.hidden || !scene ||
        scene.activationState != UISceneActivationStateForegroundActive) {
      callbacks.submitted(Result::Skipped);
      return;
    }
    if (!engine) {
      callbacks.submitted(Result::Failed);
      return;
    }
    const auto seconds = std::chrono::duration<double>(duration).count();
    auto* event = [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                               parameters:@[]
                                             relativeTime:0
                                                 duration:seconds];
    CHHapticPattern* pattern = [[CHHapticPattern alloc] initWithEvents:@[event] parameters:@[] error:nil];
    if (pattern) {
      player_ = [engine createPlayerWithPattern:pattern error:nil];
    }
    const bool submitted = [player_ startAtTime:CHHapticTimeImmediate error:nil];
    callbacks.submitted(submitted ? Result::Submitted : Result::Failed);
  }

  void RemoveObservers() {
    NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
    if (deactivated_) [center removeObserver:deactivated_];
    if (disconnected_) [center removeObserver:disconnected_];
    if (hidden_) [center removeObserver:hidden_];
    deactivated_ = nil;
    disconnected_ = nil;
    hidden_ = nil;
  }

  std::shared_ptr<Engine> engine_;
  __weak UIWindow* window_ = nil;
  id<CHHapticPatternPlayer> player_ = nil;
  id deactivated_ = nil;
  id disconnected_ = nil;
  id hidden_ = nil;
};

class IosHaptics final : public PlatformHaptics {
public:
  Result Play(const WindowHandle& window, Feedback feedback) override {
    if (TARGET_OS_SIMULATOR) {
      return Result::Unavailable;
    }
    UIWindow* platform_window = ios::GetPlatformWindow(window);
    if (!platform_window || platform_window.hidden) {
      return Result::Skipped;
    }
    switch (feedback) {
      case Feedback::Selection:
        [[[UISelectionFeedbackGenerator alloc] init] selectionChanged];
        break;
      case Feedback::Snap:
        [[[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight] impactOccurred];
        break;
      case Feedback::Success:
      case Feedback::Error: {
        const auto type = feedback == Feedback::Success
            ? UINotificationFeedbackTypeSuccess : UINotificationFeedbackTypeError;
        [[[UINotificationFeedbackGenerator alloc] init] notificationOccurred:type];
        break;
      }
    }
    return Result::Submitted;
  }

  PreparedPulse PreparePulse(const WindowHandle& window) override {
    if (![CHHapticEngine capabilitiesForHardware].supportsHaptics) {
      return {Result::Unavailable, {}};
    }
    UIWindow* platform_window = ios::GetPlatformWindow(window);
    UIWindowScene* scene = platform_window.windowScene;
    if (!platform_window || platform_window.hidden || !scene ||
        scene.activationState != UISceneActivationStateForegroundActive) {
      return {Result::Skipped, {}};
    }
    if (!engine_) {
      engine_ = std::make_shared<Engine>();
    }
    return {Result::Submitted, std::make_shared<IosPulse>(engine_, platform_window)};
  }

private:
  std::shared_ptr<Engine> engine_;
};

} // namespace

std::shared_ptr<PlatformHaptics> CreatePlatformHaptics(Runtime&) {
  return std::make_shared<IosHaptics>();
}

} // namespace huxerui::haptics::detail
