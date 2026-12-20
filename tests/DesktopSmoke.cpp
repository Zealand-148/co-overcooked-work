#include "cocos2d.h"

#include <filesystem>
#include <fstream>
#include <string>

USING_NS_CC;

namespace {

int failures = 0;
int captures = 0;

bool HasLabel(Node* node, const std::string& expected) {
    if (!node->isVisible()) return false;
    auto* label = dynamic_cast<Label*>(node);
    if (label && label->getString().find(expected) != std::string::npos) return true;
    for (auto* child : node->getChildren()) {
        if (HasLabel(child, expected)) return true;
    }
    return false;
}

void Expect(const std::string& text) {
    if (!HasLabel(Director::getInstance()->getRunningScene(), text)) {
        ++failures;
        std::ofstream("smoke.log", std::ios::app) << "missing " << text << '\n';
    }
}

void ExpectAbsent(const std::string& text) {
    if (HasLabel(Director::getInstance()->getRunningScene(), text)) {
        ++failures;
        std::ofstream("smoke.log", std::ios::app) << "unexpected " << text << '\n';
    }
}

// Coordinates are the 1280x720 design-space positions of the UI widgets
// (bottom-left origin), matching MainScene / KitchenScene layout.
void Click(float x, float y) {
    auto* view = Director::getInstance()->getOpenGLView();
    intptr_t id = 0;
    y = 720 - y;
    view->handleTouchesBegin(1, &id, &x, &y);
    view->handleTouchesEnd(1, &id, &x, &y);
}

using Key = EventKeyboard::KeyCode;

void KeyEvent(Key key, bool pressed) {
    EventKeyboard event(key, pressed);
    Director::getInstance()->getEventDispatcher()->dispatchEvent(&event);
}

void Tap(Key key) {
    KeyEvent(key, true);
    KeyEvent(key, false);
}

void Capture(const std::string& name) {
    const auto path = std::filesystem::absolute(name + ".png").generic_string();
    utils::captureScreen([](bool ok, const std::string& file) {
        if (ok) ++captures;
        std::ofstream("smoke.log", std::ios::app) << (ok ? "saved " : "failed ") << file << '\n';
    }, path);
}

constexpr int kExpectedCaptures = 17;

}  // namespace

// Opt-in visual regression sequence, run from a writable directory.
bool DesktopSmokePassed() { return failures == 0 && captures == kExpectedCaptures; }

void RunDesktopSmoke() {
    std::ofstream("smoke.log") << "StoveSquad desktop smoke\n";
    static int step = 0;
    auto* director = Director::getInstance();
    director->getScheduler()->schedule([director](float) {
        switch (step++) {
            // ---- Main menu: help, version comparison, filters, anniversary ----
            case 0: Expect("选择厨房"); Expect("同济菜单"); Capture("menu"); break;
            case 1: Click(163, 70); break;                        // 营业指南
            case 2: Expect("营业指南"); Expect("14 道菜"); Capture("guide"); break;
            case 3: Click(640, 87); break;                        // 明白了
            case 4: Expect("选择厨房"); Click(415, 70); break;    // 版本对比
            case 5: Expect("三代并排对比"); Expect("嘉定校区食堂"); Capture("versions"); break;
            case 6: Click(644, 123); break;                       // 只看 v2 关卡
            case 7:
                Expect("嘉定校区食堂");
                ExpectAbsent("学苑食堂");
                Capture("filter-v2");
                break;
            case 8: Click(661, 561); break;                       // 全部 5 关 tab
            case 9: Expect("学苑食堂"); Expect("樱花食堂"); break;
            case 10: Click(163, 134); break;                      // 校庆日 1907 开关
            case 11: Expect("校庆日 1907 · 开"); Capture("anniversary-on"); break;
            case 12: Click(1025, 120); break;                     // 樱花食堂 · 单人（校庆日）
            case 13:
                Expect("得分 0 / 520");
                Expect("校庆日 1907");
                Expect("单人主厨");
                Capture("sakura-anniversary");
                break;
            case 14: Click(1195, 665); break;                     // 暂停
            case 15: Expect("营业已暂停"); Capture("pause"); break;
            case 16: Click(640, 219); break;                      // 返回菜单

            // ---- Sunny canteen: HUD, out-of-range feedback, restart, result ----
            case 17: Expect("选择厨房"); Click(1025, 472); break; // 学苑食堂 · 单人
            case 18: Expect("得分 0 / 400"); Capture("sunny"); break;
            case 19: Tap(Key::KEY_E); break;                      // spawn is out of range
            case 20: Expect("靠近一个工位"); Capture("feedback"); break;
            case 21: Tap(Key::KEY_ESCAPE); break;
            case 22: Expect("营业已暂停"); Click(777, 369); break; // 重新开始
            case 23: Expect("得分 0 / 400"); Capture("restart"); break;
            case 24:
                for (int i = 0; i < 724; ++i) director->getRunningScene()->update(.25F);
                break;
            case 25:
                Expect("本局得分  0 / 目标 400");
                Expect("营业结束");
                Capture("result");
                break;
            case 26: Click(777, 311); break;                      // 返回菜单

            // ---- Two-seat lobby, LAN join dialog ----
            case 27: Expect("选择厨房"); Click(1125, 384); break; // 西苑食堂 · 双人房间
            case 28: Expect("营业准备"); Expect("房主地址"); Capture("lobby"); break;
            case 29: Click(640, 211); break;                      // 返回菜单
            case 30: Expect("选择厨房"); Click(715, 69); break;   // 加入或恢复房间
            case 31: Expect("加入局域网厨房"); Capture("join"); break;
            case 32: Click(640, 184); break;                      // 返回

            // ---- Remaining canteens ----
            case 33: Expect("选择厨房"); Click(1025, 384); break; // 西苑食堂 · 单人
            case 34: Expect("得分 0 / 500"); Capture("island"); break;
            case 35: Click(1195, 665); break;
            case 36: Expect("营业已暂停"); Click(640, 219); break;
            case 37: Expect("选择厨房"); Click(1025, 296); break; // 同济夜宵档 · 单人
            case 38: Expect("得分 0 / 650"); Capture("nightmarket"); break;
            case 39: Click(1195, 665); break;
            case 40: Expect("营业已暂停"); Click(640, 219); break;
            case 41: Expect("选择厨房"); Click(1025, 208); break; // 嘉定校区食堂 · 单人
            case 42: Expect("得分 0 / 550"); Capture("jiading"); break;
            case 43: Click(1195, 665); break;
            case 44: Expect("营业已暂停"); Click(640, 219); break;
            case 45: Expect("选择厨房"); Click(1025, 120); break; // 樱花食堂 · 单人（日常）
            case 46: Expect("得分 0 / 450"); Expect("樱花季"); Capture("sakura"); break;
            case 47: Click(1195, 665); break;
            case 48: Expect("营业已暂停"); Click(640, 219); break;
            case 49: Expect("选择厨房"); break;
            case 50: director->end(); break;
        }
    }, &step, .4F, false, "desktop-smoke");
}
