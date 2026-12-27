#include "AppDelegate.h"

#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
#include <imm.h>
#endif

#include "ui/GameAudio.h"
#include "ui/KitchenScene.h"
#include "ui/MainScene.h"

using cocos2d::Director;
using cocos2d::Event;
using cocos2d::EventKeyboard;
using cocos2d::EventListenerKeyboard;
using cocos2d::GLView;
using cocos2d::GLViewImpl;

AppDelegate::AppDelegate() = default;
AppDelegate::~AppDelegate() { kitchen::ui::GameAudio::Shutdown(); }

void AppDelegate::initGLContextAttrs() {
  // 颜色各占 8 位，另设深度与模板缓冲，兼容桌面和手机的渲染上下文。
  GLContextAttrs attributes{8, 8, 8, 8, 24, 8, 0};
  GLView::setGLContextAttrs(attributes);
}

bool AppDelegate::applicationDidFinishLaunching() {
  Director* director = Director::getInstance();
  GLView* view = director->getOpenGLView();
  if (view == nullptr) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || \
    (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) ||   \
    (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
    view = GLViewImpl::createWithRect(
        "Stove Squad", cocos2d::Rect(0, 0, 1280, 720), 1.0F, true);
#else
    view = GLViewImpl::create("Stove Squad");
#endif
    director->setOpenGLView(view);
  }
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
  // 仅此游戏窗口接收直接按键，中文输入法候选框不会截走 WASD / P。
  // IP 输入框仍可接收数字和英文句点，不改变用户的系统输入法设置。
  ImmAssociateContext(static_cast<GLViewImpl*>(view)->getWin32Window(),
                      nullptr);
#endif
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || \
    (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) ||   \
    (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
  // 窗口可拖动放大/最大化；F11 在窗口和全屏之间切换。
  // 设计分辨率仍由 setDesignResolutionSize 的 SHOW_ALL 负责等比留边。
  auto* desktop_view = static_cast<GLViewImpl*>(view);
  keyboard_ = EventListenerKeyboard::create();
  keyboard_->onKeyPressed = [desktop_view](EventKeyboard::KeyCode key, Event*) {
    if (key == EventKeyboard::KeyCode::KEY_M ||
        key == EventKeyboard::KeyCode::KEY_CAPITAL_M) {
      kitchen::ui::GameAudio::ToggleMusic();
      return;
    }
    if (key != EventKeyboard::KeyCode::KEY_F11) {
      return;
    }
    if (desktop_view->isFullscreen()) {
      desktop_view->setWindowed(1280, 720);
    } else {
      desktop_view->setFullscreen();
    }
  };
  director->getEventDispatcher()->addEventListenerWithFixedPriority(keyboard_,
                                                                    1);
#endif
  director->setDisplayStats(false);
  director->setAnimationInterval(1.0F / 60.0F);
  // 两端共用 1280 × 720 设计坐标，宽高比不同时等比留边，保证订单和摇杆可见。
  view->setDesignResolutionSize(1280, 720, ResolutionPolicy::SHOW_ALL);
  kitchen::ui::GameAudio::Init();
  director->runWithScene(kitchen::ui::MainScene::Create());
  return true;
}

void AppDelegate::applicationDidEnterBackground() {
  // 只有营业场景需要先停止移动。先发暂停再停引擎，避免后台返回时角色持续走动。
  if (auto* scene = dynamic_cast<kitchen::ui::KitchenScene*>(
          Director::getInstance()->getRunningScene())) {
    scene->PauseFromLifecycle();
  }
  kitchen::ui::GameAudio::PauseMusic();
  Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground() {
  Director::getInstance()->startAnimation();
  kitchen::ui::GameAudio::ResumeMusic();
}
