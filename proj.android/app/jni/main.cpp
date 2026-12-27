#include <android/log.h>
#include <jni.h>

#include <memory>

#include "AppDelegate.h"

namespace {
// 匿名命名空间把所有者限制在本文件。加载共享库后，AppDelegate 必须跨帧存在，
// 因此由静态 unique_ptr 独占它，而不能放在初始化函数的局部栈上。
std::unique_ptr<AppDelegate> application;
}  // namespace

// Cocos 的 JNI_OnLoad 调用这个 C++ 钩子。GL 视图就绪后引擎才会调用
// Application::run()，再通过虚函数进入 AppDelegate 的启动逻辑。
void cocos_android_app_init(JNIEnv*) {
  __android_log_print(ANDROID_LOG_INFO, "StoveSquad",
                      "Starting Cocos2d-x kitchen game");
  application = std::make_unique<AppDelegate>();
}
