#pragma once

/// @file
/// @brief Platform touch feedback and timed vibration for HuxerUI.
///
/// Include <huxerui/haptics.h> and link HuxerUI::Haptics, or import Haptics. Register Install() in
/// the application's application hooks. Trigger feedback from an event or a Task belonging to the original window.

#include <chrono>

#include <huxerui/app.h>

namespace huxerui::haptics {

/// @brief The interaction that a platform touch feedback effect represents.
enum class Feedback {
  /// The selected item or discrete control value changed.
  Selection,
  /// A dragged object or control snapped to a position.
  Snap,
  /// A user action completed successfully.
  Success,
  /// A user action was rejected or failed.
  Error,
};

/// @brief Outcome of submitting a feedback request to the platform.
enum class Result {
  /// The platform accepted the submission. Hardware output and playback completion are determined by the system.
  Submitted,
  /// The request was dropped because the window was inactive, the platform declined it, or a newer pulse superseded it.
  Skipped,
  /// The library was not installed, or the platform, effect, or device does not support the requested operation.
  Unavailable,
  /// The feedback value is invalid, or the pulse duration is outside the supported range.
  InvalidArgument,
  /// The Android application did not declare android.permission.VIBRATE for timed vibration.
  PermissionMissing,
  /// A platform operation failed while preparing or submitting the request.
  Failed,
};

/// @brief Installs haptics for one HuxerUI application Runtime.
/// @param context Context borrowed during application hook execution.
void Install(ApplicationContext& context);

/// @brief Submits one semantic touch feedback effect from the calling window.
/// @param feedback Interaction represented by the effect. The platform chooses its strength and timing.
/// @return Submission result. Call on the UI thread from an event or Task in a live window, outside composition.
/// Android routes this call through the window's View feedback settings and does not require VIBRATE permission.
Result Play(Feedback feedback);

/// @brief Submits one foreground vibration pulse from the calling window.
/// @param duration Pulse duration, from 10 through 500 milliseconds, inclusive.
/// @return A Task resolving on submission or rejection. The Task does not wait for the pulse to end.
/// Start the Task on the UI thread in the original window's context. An eligible request replaces the previous pulse
/// for this Runtime. Window deactivation or closure stops playback and discards any pending submission. Android and
/// supported iOS devices provide timed vibration. Android applications using it must declare android.permission.VIBRATE.
Task<Result> VibrateAsync(std::chrono::milliseconds duration);

} // namespace huxerui::haptics
