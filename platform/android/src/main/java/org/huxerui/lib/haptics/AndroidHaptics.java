package org.huxerui.lib.haptics;

import android.Manifest;
import android.content.Context;
import android.content.pm.PackageManager;
import android.media.AudioAttributes;
import android.os.Build;
import android.os.VibrationAttributes;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.os.VibratorManager;
import android.provider.Settings;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.ViewTreeObserver;

import java.lang.ref.WeakReference;

/** Maps library requests to Android touch feedback and observes the View that owns a timed pulse. */
@SuppressWarnings("deprecation")
public final class AndroidHaptics {
    // Wire values are decoded by the C++ JNI adapter.
    private static final int SUBMITTED = 0;
    private static final int SKIPPED = 1;
    private static final int UNAVAILABLE = 2;
    private static final int INVALID_ARGUMENT = 3;
    private static final int PERMISSION_MISSING = 4;

    private AndroidHaptics() {}

    public static int play(View view, int feedback) {
        if (!isActive(view)) return SKIPPED;
        final int effect;
        switch (feedback) {
            case 0: // Selection
            case 1: // Snap
                effect = Build.VERSION.SDK_INT >= 34
                        ? HapticFeedbackConstants.SEGMENT_TICK : HapticFeedbackConstants.CLOCK_TICK;
                break;
            case 2: // Success
                effect = Build.VERSION.SDK_INT >= 30
                        ? HapticFeedbackConstants.CONFIRM : HapticFeedbackConstants.VIRTUAL_KEY;
                break;
            case 3: // Error
                effect = Build.VERSION.SDK_INT >= 30
                        ? HapticFeedbackConstants.REJECT : HapticFeedbackConstants.LONG_PRESS;
                break;
            default:
                return INVALID_ARGUMENT;
        }
        return view.performHapticFeedback(effect) ? SUBMITTED : SKIPPED;
    }

    public static Pulse prepare(View view) {
        if (!isActive(view)) return new Pulse(view, null, SKIPPED);
        final Context context = view.getContext();
        if (context.checkSelfPermission(Manifest.permission.VIBRATE) != PackageManager.PERMISSION_GRANTED) {
            return new Pulse(view, null, PERMISSION_MISSING);
        }
        final Vibrator vibrator;
        if (Build.VERSION.SDK_INT >= 31) {
            final VibratorManager manager = context.getSystemService(VibratorManager.class);
            vibrator = manager == null ? null : manager.getDefaultVibrator();
        } else {
            vibrator = context.getSystemService(Vibrator.class);
        }
        if (vibrator == null || !vibrator.hasVibrator()) return new Pulse(view, null, UNAVAILABLE);
        // Android 13 applies this preference in the vibration service through USAGE_TOUCH.
        if (!view.isHapticFeedbackEnabled() || (Build.VERSION.SDK_INT < 33
                && Settings.System.getInt(context.getContentResolver(), Settings.System.HAPTIC_FEEDBACK_ENABLED, 1) == 0)) {
            return new Pulse(view, null, SKIPPED);
        }
        return new Pulse(view, vibrator, SUBMITTED);
    }

    private static boolean isActive(View view) {
        return view != null && view.isAttachedToWindow() && view.isShown() && view.hasWindowFocus();
    }

    /** A single pulse and its original window observers. All methods run on the Android main thread. */
    public static final class Pulse
            implements View.OnAttachStateChangeListener, ViewTreeObserver.OnWindowFocusChangeListener {
        private final WeakReference<View> windowView;
        private final Vibrator vibrator;
        private final int availability;
        private ViewTreeObserver observer;
        private boolean submitted;

        private Pulse(View view, Vibrator vibrator, int availability) {
            this.windowView = new WeakReference<>(view);
            this.vibrator = vibrator;
            this.availability = availability;
        }

        public int availability() {
            return availability;
        }

        public int start(int durationMillis) {
            if (availability != SUBMITTED) return availability;
            final View view = windowView.get();
            if (!isActive(view)) return SKIPPED;
            observer = view.getViewTreeObserver();
            if (!observer.isAlive()) return SKIPPED;
            observer.addOnWindowFocusChangeListener(this);
            view.addOnAttachStateChangeListener(this);

            try {
                if (Build.VERSION.SDK_INT >= 33) {
                    vibrator.vibrate(VibrationEffect.createOneShot(durationMillis, VibrationEffect.DEFAULT_AMPLITUDE),
                            VibrationAttributes.createForUsage(VibrationAttributes.USAGE_TOUCH));
                } else {
                    final AudioAttributes attributes = new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_ASSISTANCE_SONIFICATION)
                            .build();
                    if (Build.VERSION.SDK_INT >= 26) {
                        vibrator.vibrate(VibrationEffect.createOneShot(durationMillis, VibrationEffect.DEFAULT_AMPLITUDE),
                                attributes);
                    } else {
                        vibrator.vibrate(durationMillis, attributes);
                    }
                }
                submitted = true;
                return SUBMITTED;
            } catch (SecurityException exception) {
                release();
                return PERMISSION_MISSING;
            }
        }

        public void stop() {
            final boolean cancel = submitted;
            release();
            if (cancel) vibrator.cancel();
        }

        /** Releases listeners at natural expiry so later focus changes cannot cancel another vibration. */
        public void release() {
            submitted = false;
            final View view = windowView.get();
            if (view != null) view.removeOnAttachStateChangeListener(this);
            if (observer != null && observer.isAlive()) observer.removeOnWindowFocusChangeListener(this);
            observer = null;
        }

        @Override
        public void onViewAttachedToWindow(View view) {}

        @Override
        public void onViewDetachedFromWindow(View view) {
            stop();
        }

        @Override
        public void onWindowFocusChanged(boolean hasFocus) {
            if (!hasFocus) stop();
        }
    }
}
