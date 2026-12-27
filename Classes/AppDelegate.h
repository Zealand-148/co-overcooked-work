#ifndef STOVE_SQUAD_CLASSES_APP_DELEGATE_H_
#define STOVE_SQUAD_CLASSES_APP_DELEGATE_H_

#include "cocos2d.h"

// 通过私有继承接入引擎生命周期。外部只需创建应用实例，无须直接操纵平台实现。
class AppDelegate : private cocos2d::Application {
 public:
  AppDelegate();
  ~AppDelegate() override;

  void initGLContextAttrs() override;
  bool applicationDidFinishLaunching() override;
  void applicationDidEnterBackground() override;
  void applicationWillEnterForeground() override;

 private:
  // 桌面端全局键盘监听：F11 切换全屏，不依赖当前场景。
  cocos2d::EventListenerKeyboard* keyboard_{nullptr};
};

#endif  // STOVE_SQUAD_CLASSES_APP_DELEGATE_H_
