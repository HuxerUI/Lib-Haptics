#include <huxerui/haptics.h>

#include "platform_haptics.h"

#include <optional>
#include <stdexcept>
#include <utility>

namespace huxerui::haptics {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr char platform_module_name[] = "org.huxerui.lib.haptics";
constexpr auto min_duration = 10ms;
constexpr auto max_duration = 500ms;

std::optional<WindowHandle> CurrentWindow() {
  try {
    return UseWindow();
  } catch (const std::logic_error&) {
    return std::nullopt;
  }
}

bool IsActive(const WindowHandle& window) {
  return window.IsOpen() && window.LifecycleState() == WindowLifecycleState::Active;
}

class HapticsService : public std::enable_shared_from_this<HapticsService> {
  struct Request {
    WindowHandle window;
    std::chrono::milliseconds duration;
    CallbackCompletion<Result> completion;
    std::shared_ptr<detail::PlatformPulse> pulse;
    std::optional<Clock::time_point> expires_at;
    TaskHandle expiry;
  };

public:
  explicit HapticsService(TaskScope tasks) : tasks_(std::move(tasks)) {}

  ~HapticsService() {
    Interrupt();
  }

  Result Play(const WindowHandle& window, Feedback feedback) {
    return Platform().Play(window, feedback);
  }

  std::function<void()> Start(
      WindowHandle window, std::chrono::milliseconds duration, CallbackCompletion<Result> completion
  ) {
    if (!IsActive(window)) {
      completion.Complete(Result::Skipped);
      return {};
    }
    auto prepared = Platform().PreparePulse(window);
    if (!prepared.pulse) {
      completion.Complete(prepared.result);
      return {};
    }
    auto request = std::make_shared<Request>(
        Request{std::move(window), duration, completion, std::move(prepared.pulse), {}, {}}
    );
    Interrupt();
    active_ = request;

    const auto service = weak_from_this();
    const std::weak_ptr<Request> pending = request;
    try {
      request->pulse->Start(duration, {
          .can_submit = [service, pending] {
            const auto self = service.lock();
            const auto request = pending.lock();
            return self && request && self->active_ == request && IsActive(request->window);
          },
          .submitted = [service, pending](Result result) {
            const auto self = service.lock();
            if (auto request = pending.lock(); self && request && self->active_ == request) {
              self->OnSubmitted(request, result);
            }
          },
          .interrupted = [service, pending] {
            const auto self = service.lock();
            if (const auto request = pending.lock(); self && request && self->active_ == request) {
              self->Interrupt();
            }
          },
      });
    } catch (const std::exception&) {
      if (active_ == request) {
        OnSubmitted(request, Result::Failed);
      }
    }

    // AwaitCallback may release the awaiting Task while platform startup is still pending.
    return [service, pending] {
      const auto self = service.lock();
      if (const auto request = pending.lock(); self && request && self->active_ == request && !request->expires_at) {
        self->Interrupt();
      }
    };
  }

  void Interrupt() {
    // Clear the slot first so callbacks raised by Stop() cannot reach this request or its replacement.
    if (auto request = std::exchange(active_, {})) {
      request->expiry.Cancel();
      if (!request->expires_at || Clock::now() < *request->expires_at) {
        request->pulse->Stop();
      }
      request->completion.Complete(Result::Skipped);
    }
  }

private:
  detail::PlatformHaptics& Platform() {
    if (!platform_) {
      platform_ = OpenPlatformModule<std::shared_ptr<detail::PlatformHaptics>>(platform_module_name);
    }
    return *platform_;
  }

  void OnSubmitted(const std::shared_ptr<Request>& request, Result result) {
    if (result == Result::Submitted) {
      // This timer releases ownership only. The platform effect itself contains the requested duration.
      request->expires_at = Clock::now() + request->duration;
      request->expiry = tasks_.Launch(Expire(weak_from_this(), request, *request->expires_at));
    } else {
      active_.reset();
      request->pulse->Stop();
    }
    request->completion.Complete(result);
  }

  static Task<void> Expire(
      std::weak_ptr<HapticsService> service, std::weak_ptr<Request> pending, Clock::time_point deadline
  ) {
    const auto remaining = deadline - Clock::now();
    if (remaining > Clock::duration::zero()) {
      co_await Delay(remaining);
    }
    const auto self = service.lock();
    if (const auto request = pending.lock(); self && request && self->active_ == request) {
      self->active_.reset();
    }
  }

  TaskScope tasks_;
  std::shared_ptr<detail::PlatformHaptics> platform_;
  std::shared_ptr<Request> active_;
};

std::shared_ptr<HapticsService> InstalledService() {
  try {
    return UseService<HapticsService>();
  } catch (const std::logic_error&) {
    return {};
  }
}

} // namespace

void Install(ApplicationContext& context) {
  context.RegisterPlatformModule<std::shared_ptr<detail::PlatformHaptics>>(
      platform_module_name, detail::CreatePlatformHaptics
  );
  auto service = std::make_shared<HapticsService>(UseApplicationTaskScope());
  context.Provide(service);
  context.OnLifecycleChanged([service = std::weak_ptr<HapticsService>(service)](ApplicationLifecycleState state) {
    if (state != ApplicationLifecycleState::Active &&
        UseApplication().LifecycleState() != ApplicationLifecycleState::Active) {
      if (const auto installed = service.lock()) {
        installed->Interrupt();
      }
    }
  });
}

Result Play(Feedback feedback) {
  switch (feedback) {
    case Feedback::Selection:
    case Feedback::Snap:
    case Feedback::Success:
    case Feedback::Error:
      break;
    default:
      return Result::InvalidArgument;
  }

  const auto window = CurrentWindow();
  if (!window || !IsActive(*window)) {
    return Result::Skipped;
  }
  const auto service = InstalledService();
  if (!service) {
    return Result::Unavailable;
  }
  try {
    return service->Play(*window, feedback);
  } catch (const std::exception&) {
    return Result::Failed;
  }
}

Task<Result> VibrateAsync(std::chrono::milliseconds duration) {
  if (duration < min_duration || duration > max_duration) {
    co_return Result::InvalidArgument;
  }
  const auto window = CurrentWindow();
  if (!window || !IsActive(*window)) {
    co_return Result::Skipped;
  }
  const auto service = InstalledService();
  if (!service) {
    co_return Result::Unavailable;
  }
  co_return co_await AwaitCallback<Result>([service, window = *window, duration](CallbackCompletion<Result> completion) {
    try {
      return service->Start(window, duration, completion);
    } catch (const std::exception&) {
      completion.Complete(Result::Failed);
      return std::function<void()>{};
    }
  });
}

} // namespace huxerui::haptics
