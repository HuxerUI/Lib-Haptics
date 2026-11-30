#pragma once

#include <functional>
#include <memory>

#include <huxerui/haptics.h>

namespace huxerui::haptics::detail {

/// Callbacks run on the UI thread and refer to the request that owns the platform pulse.
/// Check the submission guard immediately before starting the platform player, including after asynchronous startup.
struct PulseCallbacks {
  std::function<bool()> can_submit;
  std::function<void(Result)> submitted;
  std::function<void()> interrupted;
};

class PlatformPulse {
public:
  virtual ~PlatformPulse() = default;

  virtual void Start(std::chrono::milliseconds duration, PulseCallbacks callbacks) = 0;

  /// Stops pending or ongoing playback. Destruction only releases resources after natural expiry.
  virtual void Stop() noexcept = 0;
};

struct PreparedPulse {
  Result result;
  std::shared_ptr<PlatformPulse> pulse;
};

class PlatformHaptics {
public:
  virtual ~PlatformHaptics() = default;

  virtual Result Play(const WindowHandle& window, Feedback feedback) = 0;

  /// Checks platform prerequisites without changing any currently playing pulse.
  virtual PreparedPulse PreparePulse(const WindowHandle& window) = 0;
};

std::shared_ptr<PlatformHaptics> CreatePlatformHaptics(Runtime& runtime);

} // namespace huxerui::haptics::detail
