#include "cocos2d.h"

#include <filesystem>
#include <fstream>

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

// Inject keyboard events, then advance the same 30 Hz simulation as a live match.
// Applying input with dt=0 lets movement start and stop exactly on tick boundaries.
void Advance(int ticks) {
    auto* scene = Director::getInstance()->getRunningScene();
    for (int i = 0; i < ticks; ++i) scene->update(1.F / 30);
}

void Walk(Key key, int ticks) {
    auto* scene = Director::getInstance()->getRunningScene();
    KeyEvent(key, true);
    scene->update(0);
    Advance(ticks);
    KeyEvent(key, false);
    scene->update(0);
}

void Capture(const std::string& name) {
    const auto path = std::filesystem::absolute(name + ".png").generic_string();
    utils::captureScreen([](bool ok, const std::string& file) {
        if (ok) ++captures;
        std::ofstream("smoke.log", std::ios::app) << (ok ? "saved " : "failed ") << file << '\n';
    }, path);
}

}  // namespace

// Opt-in visual regression sequence, run from a writable directory.
bool DesktopSmokePassed() { return failures == 0 && captures == 13; }

void RunDesktopSmoke() {
    std::ofstream("smoke.log") << "StoveSquad desktop smoke\n";
    static int step = 0;
    auto* director = Director::getInstance();
    director->getScheduler()->schedule([director](float) {
        switch (step++) {
            case 0: Expect("选择厨房"); Capture("menu"); break;
            case 1: Click(293, 76); break;
            case 2: Expect("切菜约"); Capture("guide"); break;
            case 3: Click(645, 133); break;
            case 4: Click(738, 402); break;
            case 5: Expect("得分 0 / 400"); Capture("sunny"); break;
            case 6: KeyEvent(Key::KEY_D, true); break;
            case 7: KeyEvent(Key::KEY_D, false); Tap(Key::KEY_E); break;
            case 8: Expect("靠近一个工位"); Capture("feedback"); break;
            case 9: Tap(Key::KEY_ESCAPE); break;
            case 10: Expect("营业已暂停"); Capture("pause"); break;
            case 11: Tap(Key::KEY_R); break;
            case 12: Expect("得分 0 / 400"); Capture("restart"); break;
            case 13:
                Walk(Key::KEY_W, 5);
                Walk(Key::KEY_A, 21);
                Walk(Key::KEY_S, 54);
                Tap(Key::KEY_E);  // Pick up a plate.
                Walk(Key::KEY_D, 50);
                Tap(Key::KEY_E);  // Leave it on the assembly counter.
                Walk(Key::KEY_A, 29);
                Walk(Key::KEY_W, 54);
                Walk(Key::KEY_A, 48);
                Tap(Key::KEY_E);  // Fetch a tomato.
                Walk(Key::KEY_D, 77);
                Tap(Key::KEY_E);
                Advance(40);
                Expect("番茄 切配"); Capture("cutting");
                break;
            case 14:
                Advance(45);
                Tap(Key::KEY_E);
                Walk(Key::KEY_D, 38);
                Tap(Key::KEY_E);
                Advance(127);
                Expect("番茄 快取"); Capture("cooked");
                break;
            case 15:
                Tap(Key::KEY_E);
                Walk(Key::KEY_S, 54);
                Walk(Key::KEY_A, 38);
                Tap(Key::KEY_E);  // Combine with the plate.
                Walk(Key::KEY_D, 41);
                Tap(Key::KEY_E);  // Deliver order #1.
                Expect("得分 100 / 400"); Capture("served");
                break;
            case 16: Tap(Key::KEY_ESCAPE); break;
            case 17: Tap(Key::KEY_ESCAPE); break;
            case 18:
                // Exercise timeout and the result modal through normal fixed-step simulation.
                for (int i = 0; i < 724; ++i) director->getRunningScene()->update(.25F);
                break;
            case 19: Expect("本局得分  100 / 目标 400"); Capture("result"); break;
            case 20: Click(773, 309); break;
            case 21: Click(738, 212); break;
            case 22: Expect("得分 0 / 500"); Capture("island"); break;
            case 23: Click(1130, 51); break;
            case 24: Click(719, 109); break;
            case 25: Expect("加入局域网厨房"); Capture("join"); break;
            case 26: Click(633, 181); break;
            case 27: Click(1020, 401); break;
            case 28: Expect("房主地址"); Capture("lobby"); break;
            case 30: director->end(); break;
        }
    }, &step, .4F, false, "desktop-smoke");
}
