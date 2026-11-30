# Lib-Haptics

Lib-Haptics provides native touch feedback and short, timed vibration pulses for HuxerUI applications.
Use `huxerui::haptics::Play()` for feedback tied to an interaction, and `huxerui::haptics::VibrateAsync()`
for a single pulse with a specified duration.

## Platform support

| Platform | `Play()` | `VibrateAsync()` |
| --- | --- | --- |
| Android | All four feedback effects through the active window's `View` | Available on devices with a vibrator when the app declares `android.permission.VIBRATE` |
| iOS | All four feedback effects through UIKit on physical devices | Available on devices that support Core Haptics |
| macOS | `Snap` through AppKit on the key window | Unavailable |
| Windows, Linux, Web | Unavailable | Unavailable |

The system determines feedback strength and whether the device produces a physical effect. Apps can call
the same API on every platform and handle availability through `Result`. The iOS preview targets iOS 15
or later, and native macOS CMake builds default to macOS 12.0.

## Installation

Use the HuxerUI 0.5.5 SDK. The CMake build requires CMake 3.20 or later and a C++20 toolchain. Add **one**
of the following `huxerui_use_library()` declarations after `huxerui_add_app()` in your application's
`CMakeLists.txt`. Replace `my_app` with your application target.

### Pin a Git tag

Set `LIB_HAPTICS_TAG` to an existing tag in the upstream repository. Pass the plain tag name.
`huxerui_use_library()` resolves it under `refs/tags/`. For an untagged revision, use the commit form below.

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Haptics
    URL "https://github.com/HuxerUI/Lib-Haptics.git"
    TAG "${LIB_HAPTICS_TAG}"
)
```

### Pin a Git commit

Pass the full 40-character Git commit SHA to `COMMIT`. A commit pin fixes the exact revision for reproducible builds.

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Haptics
    URL "https://github.com/HuxerUI/Lib-Haptics.git"
    COMMIT "e695cf73a2e54279cf6ed7d36f4ddf70036338bb"
)
```

Remote integration requires an HTTPS Git `URL` and exactly one of `TAG` or `COMMIT`.

### Use a local checkout

Set `PATH` to the directory containing Lib-Haptics' `CMakeLists.txt`, such as a checkout next to your application.

```cmake
huxerui_use_library(my_app
    TARGET HuxerUI::Haptics
    PATH "${CMAKE_CURRENT_SOURCE_DIR}/../Lib-Haptics"
)
```

### mcpp

For an mcpp application, add `Haptics` to the existing `[dependencies]` table in `mcpp.toml` and adjust
the path to your checkout. The package uses C++23 and declares HuxerUI 0.5.5 as a dependency.
Use `import Haptics;` to access the shared API.

```toml
[dependencies]
Haptics = { path = "../Lib-Haptics" }
```

## Quick start

Include `<huxerui/haptics.h>` and register `huxerui::haptics::Install` in `AppOptions::application_hooks`.
Call `Play()` from a UI event or task in an active window. Start `VibrateAsync()` on the UI thread using a
task scope from the originating window. Trigger both operations outside composition.

```cpp
#include <huxerui/haptics.h>
#include <huxerui/huxerui.h>

using namespace huxerui;
using namespace std::chrono_literals;

View App() {
  const auto tasks = UseTaskScope();

  return Column{
      Button("Selection").OnClick([] {
        haptics::Play(haptics::Feedback::Selection);
      }),
      Button("Vibrate for 120 ms").OnClick([tasks] {
        tasks.Launch([]() -> Task<void> {
          co_await haptics::VibrateAsync(120ms);
        });
      }),
  };
}

const Application application{
    App,
    {.application_hooks = {haptics::Install}},
};
```

### Android permission

For timed vibration, add the following line directly under `<manifest>` in the application's
`AndroidManifest.xml`. Android touch feedback through `Play()` works without this declaration and follows
the `View` feedback settings.

```xml
<uses-permission android:name="android.permission.VIBRATE" />
```

The Android library Gradle project uses `minSdk` 23 and `compileSdk` 36. The HuxerUI Android shell includes
the Java bridge through the generated library graph. For a custom Gradle shell, add the Android library
project or its AAR as a dependency to package the bridge and its consumer ProGuard rules.
[Android Gradle configuration](platform/android/build.gradle)

## API behavior

`Play(Feedback)` returns a `Result` synchronously. The feedback value describes the interaction and the platform selects the effect.

| `Feedback` | Interaction |
| --- | --- |
| `Selection` | A selected item or a discrete control value changed. |
| `Snap` | A dragged object or control snapped into position. |
| `Success` | A user action completed successfully. |
| `Error` | A user action was rejected or failed. |

`VibrateAsync(duration)` accepts durations from **10 to 500 ms**, inclusive. Its `Task<Result>` resolves
on submission or rejection, so a submitted pulse may still be playing when the task returns. Each HuxerUI
Runtime owns one current pulse. A new request replaces it after passing the platform's preparation checks.
Deactivation or closure of the originating window stops playback and discards any pending submission.
Canceling an awaiting task discards its request while submission is pending. Once submitted, the pulse
follows the window lifecycle independently of the task.

### Results

| `Result` | Meaning |
| --- | --- |
| `Submitted` | The platform accepted the request. Hardware output and playback completion are determined by the system. |
| `Skipped` | The window was inactive, the platform declined the request, or a newer request superseded the pending pulse. |
| `Unavailable` | The library was not installed, or the platform, device, or feedback effect does not support the operation. |
| `InvalidArgument` | The feedback value is invalid or the pulse duration is out of range. |
| `PermissionMissing` | The Android app lacks `android.permission.VIBRATE` for timed vibration. |
| `Failed` | A platform operation failed while preparing or submitting the request. |

See the [public header](include/huxerui/haptics.h) for the full API contract.

## Preview

The preview shows the submission status for all four touch effects and for 40 ms, 120 ms, and 300 ms pulses.
From `examples/preview`, run `huxerui run android` or `huxerui run ios` with the corresponding platform
toolchain. Use a physical device to evaluate the feedback. [Preview source](examples/preview/src/app.cpp)

## License

Lib-Haptics is available under the [MIT License](LICENSE).
