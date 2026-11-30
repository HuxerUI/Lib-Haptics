#include <huxerui/haptics.h>
#include <huxerui/huxerui.h>

#include <string>

using namespace huxerui;

namespace {

using namespace std::chrono_literals;
using haptics::Feedback;
using haptics::Result;

const char* Describe(Result result) {
  switch (result) {
    case Result::Submitted: return "Submitted to the system";
    case Result::Skipped: return "Skipped";
    case Result::Unavailable: return "Unavailable on this device";
    case Result::InvalidArgument: return "Invalid argument";
    case Result::PermissionMissing: return "VIBRATE permission is missing";
    case Result::Failed: return "Platform request failed";
  }
  return "Unknown result";
}

} // namespace

View App() {
  const auto tasks = UseTaskScope();
  const auto status = UseState(std::string("Choose a feedback effect"));
  const auto play = [status](Feedback feedback) {
    status = Describe(haptics::Play(feedback));
  };
  const auto vibrate = [status, tasks](std::chrono::milliseconds duration) {
    tasks.Launch([status, duration]() -> Task<void> {
      const auto result = co_await haptics::VibrateAsync(duration);
      status = std::to_string(duration.count()) + " ms · " + Describe(result);
    });
  };

  return Column{
      Text("Touch feedback"),
      Row{
          Button("Selection").OnClick([play] { play(Feedback::Selection); }),
          Button("Snap").OnClick([play] { play(Feedback::Snap); }),
      }.With(Spacing(8.F)),
      Row{
          Button("Success").OnClick([play] { play(Feedback::Success); }),
          Button("Error").OnClick([play] { play(Feedback::Error); }),
      }.With(Spacing(8.F)),
      Text("Timed vibration"),
      Row{
          Button("40 ms").OnClick([vibrate] { vibrate(40ms); }),
          Button("120 ms").OnClick([vibrate] { vibrate(120ms); }),
          Button("300 ms").OnClick([vibrate] { vibrate(300ms); }),
      }.With(Spacing(8.F)),
      Text(static_cast<std::string>(status)),
  }.With(Padding(16.F), Spacing(12.F));
}

const Application application{
    App,
    {
        .window = {
            .title = "Haptics Preview",
        },
        .application_hooks = {huxerui::haptics::Install},
    }
};
