#include "AppDelegate.h"

#include "ui/KitchenScene.h"
#include "ui/MainScene.h"

USING_NS_CC;

AppDelegate::AppDelegate() = default;
AppDelegate::~AppDelegate() = default;

void AppDelegate::initGLContextAttrs() {
    GLContextAttrs attributes{8, 8, 8, 8, 24, 8, 0};
    GLView::setGLContextAttrs(attributes);
}

bool AppDelegate::applicationDidFinishLaunching() {
    Director* director = Director::getInstance();
    GLView* view = director->getOpenGLView();
    if (view == nullptr) {
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32) || (CC_TARGET_PLATFORM == CC_PLATFORM_MAC) || (CC_TARGET_PLATFORM == CC_PLATFORM_LINUX)
        view = GLViewImpl::createWithRect("Stove Squad", Rect(0, 0, 1280, 720));
#else
        view = GLViewImpl::create("Stove Squad");
#endif
        director->setOpenGLView(view);
    }
    director->setDisplayStats(false);
    director->setAnimationInterval(1.0F / 60.0F);
    // Show all gameplay on phones, tablets and cutout screens; never clip orders/buttons.
    view->setDesignResolutionSize(1280, 720, ResolutionPolicy::SHOW_ALL);
    director->runWithScene(kitchen::ui::MainScene::Create());
    return true;
}

void AppDelegate::applicationDidEnterBackground() {
    if (auto* scene = dynamic_cast<kitchen::ui::KitchenScene*>(Director::getInstance()->getRunningScene())) {
        scene->PauseFromLifecycle();
    }
    Director::getInstance()->stopAnimation();
}

void AppDelegate::applicationWillEnterForeground() {
    Director::getInstance()->startAnimation();
}
