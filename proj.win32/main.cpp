#include "AppDelegate.h"

#ifdef STOVE_DESKTOP_SMOKE
void RunDesktopSmoke();
bool DesktopSmokePassed();

class SmokeApp : public AppDelegate {
public:
    bool applicationDidFinishLaunching() override {
        if (!AppDelegate::applicationDidFinishLaunching()) return false;
        RunDesktopSmoke();
        return true;
    }
};
#endif

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int) {
#ifdef STOVE_DESKTOP_SMOKE
    if (std::wstring(args) == L"--smoke-test") {
        SmokeApp app;
        const int status = cocos2d::Application::getInstance()->run();
        return status == 0 && DesktopSmokePassed() ? 0 : 1;
    }
#endif
    AppDelegate app;
    return cocos2d::Application::getInstance()->run();
}
