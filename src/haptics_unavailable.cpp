#include "platform_haptics.h"

namespace huxerui::haptics::detail {
namespace {

class UnavailableHaptics final : public PlatformHaptics {
public:
  Result Play(const WindowHandle&, Feedback) override {
    return Result::Unavailable;
  }

  PreparedPulse PreparePulse(const WindowHandle&) override {
    return {Result::Unavailable, {}};
  }
};

} // namespace

std::shared_ptr<PlatformHaptics> CreatePlatformHaptics(Runtime&) {
  return std::make_shared<UnavailableHaptics>();
}

} // namespace huxerui::haptics::detail
