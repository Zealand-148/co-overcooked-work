#include <memory>

#include <android/log.h>
#include <jni.h>

#include "AppDelegate.h"

namespace {
std::unique_ptr<AppDelegate> application;
}

void cocos_android_app_init(JNIEnv*) {
    __android_log_print(ANDROID_LOG_INFO, "StoveSquad", "Starting Cocos2d-x kitchen game");
    application = std::make_unique<AppDelegate>();
}
