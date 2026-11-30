#include "platform_haptics.h"

#include <huxerui/macos/platform_registry.h>

#import <AppKit/AppKit.h>

namespace huxerui::haptics::detail {
namespace {

class MacosHaptics final : public PlatformHaptics {
public:
  Result Play(const WindowHandle& window, Feedback feedback) override {
    if (feedback != Feedback::Snap) {
      return Result::Unavailable;
    }
    NSWindow* platform_window = macos::GetPlatformWindow(window);
    if (!platform_window || !platform_window.isKeyWindow) {
      return Result::Skipped;
    }
    // AppKit selects a performer for the current input device and user preferences.
    [NSHapticFeedbackManager.defaultPerformer performFeedbackPattern:NSHapticFeedbackPatternAlignment
                                                     performanceTime:NSHapticFeedbackPerformanceTimeNow];
    return Result::Submitted;
  }

  PreparedPulse PreparePulse(const WindowHandle&) override {
    return {Result::Unavailable, {}};
  }
};

} // namespace

std::shared_ptr<PlatformHaptics> CreatePlatformHaptics(Runtime&) {
  return std::make_shared<MacosHaptics>();
}

} // namespace huxerui::haptics::detail
