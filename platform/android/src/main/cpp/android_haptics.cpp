#include "platform_haptics.h"

#include <huxerui/android/platform_registry.h>

#include <stdexcept>

namespace huxerui::haptics::detail {
namespace {

void CheckJni(JNIEnv* environment) {
  if (environment->ExceptionCheck()) {
    environment->ExceptionClear();
    throw std::runtime_error("The Android haptics request failed");
  }
}

/// The Android UI thread owns the adapter and its pulses. Retain the VM for later calls instead of a borrowed JNIEnv.
class GlobalReference {
public:
  GlobalReference(JNIEnv* environment, jobject object) {
    environment->GetJavaVM(&vm_);
    object_ = environment->NewGlobalRef(object);
    CheckJni(environment);
    if (!object_) {
      throw std::runtime_error("Could not retain an Android haptics object");
    }
  }

  GlobalReference(const GlobalReference&) = delete;
  GlobalReference& operator=(const GlobalReference&) = delete;

  ~GlobalReference() {
    if (const auto environment = Environment()) {
      environment->DeleteGlobalRef(object_);
    }
  }

  JNIEnv* Environment() const noexcept {
    JNIEnv* environment = nullptr;
    vm_->GetEnv(reinterpret_cast<void**>(&environment), JNI_VERSION_1_6);
    return environment;
  }

  jobject Object() const noexcept {
    return object_;
  }

private:
  JavaVM* vm_ = nullptr;
  jobject object_ = nullptr;
};

android::LocalRef<jclass> LoadBridge(JNIEnv* environment, jobject context) {
  // Use the app's loader for the packaged library class, including calls made after the original JNI frame exits.
  const android::LocalRef<jclass> context_class(environment, environment->GetObjectClass(context));
  const auto get_loader = environment->GetMethodID(context_class.Get(), "getClassLoader", "()Ljava/lang/ClassLoader;");
  CheckJni(environment);
  const android::LocalRef<jobject> loader(environment, environment->CallObjectMethod(context, get_loader));
  CheckJni(environment);
  const android::LocalRef<jclass> loader_class(environment, environment->GetObjectClass(loader.Get()));
  const auto load_class = environment->GetMethodID(
      loader_class.Get(), "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"
  );
  CheckJni(environment);
  const auto name = android::Utf8ToJavaString(environment, "org.huxerui.lib.haptics.AndroidHaptics");
  android::LocalRef<jclass> bridge(
      environment, static_cast<jclass>(environment->CallObjectMethod(loader.Get(), load_class, name.Get()))
  );
  CheckJni(environment);
  return bridge;
}

Result DecodeResult(jint result) {
  switch (result) {
    case 0: return Result::Submitted;
    case 1: return Result::Skipped;
    case 2: return Result::Unavailable;
    case 3: return Result::InvalidArgument;
    case 4: return Result::PermissionMissing;
    default: return Result::Failed;
  }
}

class AndroidPulse final : public PlatformPulse {
public:
  AndroidPulse(JNIEnv* environment, jobject pulse, jclass type) : pulse_(environment, pulse) {
    start_ = environment->GetMethodID(type, "start", "(I)I");
    CheckJni(environment);
    stop_ = environment->GetMethodID(type, "stop", "()V");
    CheckJni(environment);
    release_ = environment->GetMethodID(type, "release", "()V");
    CheckJni(environment);
  }

  ~AndroidPulse() override {
    CallCleanup(release_);
  }

  void Start(std::chrono::milliseconds duration, PulseCallbacks callbacks) override {
    if (!callbacks.can_submit()) {
      callbacks.submitted(Result::Skipped);
      return;
    }
    auto* environment = pulse_.Environment();
    const jint result = environment->CallIntMethod(pulse_.Object(), start_, static_cast<jint>(duration.count()));
    CheckJni(environment);
    callbacks.submitted(DecodeResult(result));
  }

  void Stop() noexcept override {
    CallCleanup(stop_);
  }

private:
  void CallCleanup(jmethodID method) noexcept {
    if (auto* environment = pulse_.Environment()) {
      environment->CallVoidMethod(pulse_.Object(), method);
      if (environment->ExceptionCheck()) {
        environment->ExceptionClear();
      }
    }
  }

  GlobalReference pulse_;
  jmethodID start_ = nullptr;
  jmethodID stop_ = nullptr;
  jmethodID release_ = nullptr;
};

class AndroidHaptics final : public PlatformHaptics {
public:
  explicit AndroidHaptics(const android::PlatformEnv& platform)
      : bridge_(platform.jni, LoadBridge(platform.jni, platform.context).Get()) {
    auto* environment = platform.jni;
    const auto bridge = Type();
    play_ = environment->GetStaticMethodID(bridge, "play", "(Landroid/view/View;I)I");
    CheckJni(environment);
    prepare_ = environment->GetStaticMethodID(
        bridge, "prepare", "(Landroid/view/View;)Lorg/huxerui/lib/haptics/AndroidHaptics$Pulse;"
    );
    CheckJni(environment);
  }

  Result Play(const WindowHandle& window, Feedback feedback) override {
    const auto view = android::GetWindowView(window);
    if (!view) {
      return Result::Skipped;
    }
    auto* environment = bridge_.Environment();
    const jint result = environment->CallStaticIntMethod(Type(), play_, view.Get(), static_cast<jint>(feedback));
    CheckJni(environment);
    return DecodeResult(result);
  }

  PreparedPulse PreparePulse(const WindowHandle& window) override {
    const auto view = android::GetWindowView(window);
    if (!view) {
      return {Result::Skipped, {}};
    }
    auto* environment = bridge_.Environment();
    const android::LocalRef<jobject> pulse(environment, environment->CallStaticObjectMethod(Type(), prepare_, view.Get()));
    CheckJni(environment);
    const android::LocalRef<jclass> type(environment, environment->GetObjectClass(pulse.Get()));
    const auto availability = environment->GetMethodID(type.Get(), "availability", "()I");
    CheckJni(environment);
    const auto result = DecodeResult(environment->CallIntMethod(pulse.Get(), availability));
    CheckJni(environment);
    if (result != Result::Submitted) {
      return {result, {}};
    }
    return {result, std::make_shared<AndroidPulse>(environment, pulse.Get(), type.Get())};
  }

private:
  jclass Type() const noexcept {
    return static_cast<jclass>(bridge_.Object());
  }

  GlobalReference bridge_;
  jmethodID play_ = nullptr;
  jmethodID prepare_ = nullptr;
};

} // namespace

std::shared_ptr<PlatformHaptics> CreatePlatformHaptics(Runtime& runtime) {
  return std::make_shared<AndroidHaptics>(android::GetPlatformEnv(runtime));
}

} // namespace huxerui::haptics::detail
