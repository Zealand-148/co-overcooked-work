// Windows 可选的图形集成测试。从 Cocos 输入事件进入，不写入会话内部状态。
// 运行需要可用的 OpenGL 环境。截图和测试日志保存到测试程序旁的 Save 目录。
#include "AppDelegate.h"
#include "ui/KitchenScene.h"
#include "ui/GameAudio.h"

#include <chrono>
#include <cstdlib>
#include <thread>
#include <fstream>
#include <stdexcept>

USING_NS_CC;

namespace {

using Key = EventKeyboard::KeyCode;

void Frame(float dt = 1.f / 60) {
    Director::getInstance()->mainLoop(dt);
}

// 只查询可见节点。隐藏弹窗中的同名按钮不能让断言误通过。
bool HasText(Node* root, const std::string& text) {
    if (!root->isVisible()) return false;
    auto* label = dynamic_cast<Label*>(root);
    if (label && label->getString() == text) return true;
    for (auto* child : root->getChildren()) {
        if (HasText(child, text)) return true;
    }
    return false;
}

void Expect(const std::string& text) {
    if (!HasText(Director::getInstance()->getRunningScene(), text))
        throw std::runtime_error("Missing label: " + text);
}

void Press(Key key, bool down) {
    EventKeyboard event(key, down);
    Director::getInstance()->getEventDispatcher()->dispatchEvent(&event);
}

void KeyTap(Key key) {
    Press(key, true);
    Press(key, false);
    Frame();
}

// 坐标按游戏设计分辨率填写。GLView 的触摸原点在左上，场景原点在左下。
void Tap(float x, float y) {
    auto* view = Director::getInstance()->getOpenGLView();
    intptr_t id = 9;
    const auto viewport = view->getViewPortRect();
    x = viewport.origin.x + x * view->getScaleX();
    y = viewport.origin.y + (720 - y) * view->getScaleY();
    view->handleTouchesBegin(1, &id, &x, &y);
    view->handleTouchesEnd(1, &id, &x, &y);
    Frame();
    Frame();
}

void Picture(const std::string& filename) {
    // 文件由引擎异步输出，等待回调期间只刷新画面，不额外推进游戏时钟。
    auto done = std::make_shared<int>(0);
    utils::captureScreen([done](bool success, const std::string&) { *done = success ? 1 : -1; }, filename);
    for (int i = 0; i < 500 && !*done; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        Frame(0.f);
    }
    if (*done != 1) throw std::runtime_error("Could not save " + filename);
}

void TypeAddress(const std::string& ip) {
    Press(Key::KEY_LEFT_CTRL, true);
    KeyTap(Key::KEY_A);
    Press(Key::KEY_LEFT_CTRL, false);
    for (char c : ip) {
        KeyTap(c == '.' ? Key::KEY_PERIOD : static_cast<Key>(static_cast<int>(Key::KEY_0) + c - '0'));
    }
}

void CheckJoinField(bool fullscreen) {
    auto* view = static_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    Tap(640, 412);
    glfwPollEvents();
    Frame();
    // 原生 Win32 EDIT 曾抢走主窗口焦点，在 GLFW 全屏下引起自动最小化。
    const HWND window = view->getWin32Window();
    if (FindWindowExW(window, nullptr, L"EDIT", nullptr) || IsIconic(window) ||
        view->isFullscreen() != fullscreen)
        throw std::runtime_error("Join field created a focus-stealing child or lost fullscreen");
    TypeAddress("127.0.0.2");
    KeyTap(Key::KEY_BACKSPACE);
    KeyTap(Key::KEY_1);
    KeyTap(Key::KEY_LEFT_ARROW);
    KeyTap(Key::KEY_DELETE);
    KeyTap(Key::KEY_1);
    Expect("127.0.0.1");
    KeyTap(Key::KEY_ENTER);
    KeyTap(Key::KEY_8);
    Expect("127.0.0.1");
}

// 显式启用才切换显示模式和使用联机端口。用本机房主验证完整的加入流程。
void CheckFullscreenJoin() {
    using namespace kitchen;
    RoomController room(LevelId::SunnyKitchen, true);
    LanTransport host;
    if (!host.StartHost(kDefaultPort,
            [&](const std::string& name, const std::string& token) { return room.Join(name, token); },
            [&](int id, const Command& cmd) {
                auto result = room.Apply(id, cmd);
                return Json{{"protocol", kProtocolVersion}, {"type", "ack"}, {"sequence", cmd.sequence},
                            {"accepted", result.accepted}, {"message", result.message}};
            },
            [&](int id) { room.MarkConnected(id, false); },
            [&] { return room.SnapshotMessage(); }, [](const std::string&) {}))
        throw std::runtime_error("Test requires a free TCP 47077");
    auto* prefs = UserDefault::getInstance();
    const auto savedHost = prefs->getStringForKey("lan_last_host");
    const auto savedToken = prefs->getStringForKey("lan_reconnect_token");
    KeyTap(Key::KEY_F11);
    glfwPollEvents();
    Frame();
    Tap(833, 92);
    Expect("加入双人厨房");
    CheckJoinField(true);
    Tap(640, 412);
    TypeAddress("127.0.0.1");
    Picture("join-fullscreen.png");
    Tap(savedToken.empty() ? 640.f : 779.f, 270);
    for (int wait = 0; wait < 200 && !room.Snapshot().players[1].connected; ++wait) {
        Frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (int wait = 0; wait < 100 && !HasText(Director::getInstance()->getRunningScene(), "准备"); ++wait) {
        Frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    prefs->setStringForKey("lan_last_host", savedHost);
    prefs->setStringForKey("lan_reconnect_token", savedToken);
    prefs->flush();
    Expect("学苑食堂  ·  双人备餐");
    Expect("准备");
    auto* view = static_cast<GLViewImpl*>(Director::getInstance()->getOpenGLView());
    if (!room.Snapshot().players[1].connected || !view->isFullscreen() || IsIconic(view->getWin32Window()))
        throw std::runtime_error("Partner failed to enter the lobby in fullscreen");
    Tap(640, 200);
    KeyTap(Key::KEY_F11);
    glfwPollEvents();
    Frame();
    Expect("单人开始");
    host.Stop();
}

void Go(float x, float y, const std::string& caption) {
    Tap(x, y);
    for (int i = 0; i < 330; ++i) {
        for (auto* node : Director::getInstance()->getRunningScene()->getChildren()) {
            if (dynamic_cast<kitchen::ui::Button*>(node) && HasText(node, caption)) return;
        }
        Frame(1.f / 30);
    }
    throw std::runtime_error("Did not reach " + caption);
}

// 实际走到工位再点第二次，测试绕行和加工，保留正常订单时限。
void Use(float x, float y, const std::string& action) {
    Go(x, y, action);
    Tap(x, y);
}

void Cook(float x, float y, const std::string& pickup, float board_x, float stove_x) {
    Use(x, y, pickup);
    Use(board_x, 536, "切配");
    for (int i = 0; i < 80; ++i) Frame(1.f / 30);
    Expect("取出");
    Tap(board_x, 536);
    Use(stove_x, 536, "加热");
    for (int i = 0; i < 125; ++i) Frame(1.f / 30);
    Expect("取出");
    Tap(stove_x, 536);
}

void Plate(float table_x) {
    Use(table_x, 171, "放下");
    Use(402, 171, "取餐盘");
    Use(table_x, 171, "合并装盘");
}

// 已成盘的单食材菜品可以留在台面，再加一份青菜完成任务菜。
void AddGreens(float table_x, float board_x, float stove_x) {
    Tap(table_x, 171);
    Cook(361, 536, "取青菜", board_x, stove_x);
    Use(table_x, 171, "合并装盘");
}

}  // namespace

int RunSceneTests(AppDelegate& app) {
    std::ofstream log(FileUtils::getInstance()->getWritablePath() + "scenes.log");
    try {
        if (!glfwInit()) throw std::runtime_error("GLFW init failed");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        app.initGLContextAttrs();
        if (!app.applicationDidFinishLaunching()) throw std::runtime_error("Startup failed");
        Frame();
        Frame();
        Expect("单人开始");
        Picture("menu.png");
        Tap(833, 92);
        Expect("加入双人厨房");
        CheckJoinField(false);
        Tap(640, 412);
        TypeAddress("192.168.1.20");
        Picture("join.png");
        log << "PASS windowed inline IPv4 editing, focus, navigation and delete" << std::endl;
        if (!kitchen::ui::IsValidIpv4("192.168.0.7") || kitchen::ui::IsValidIpv4("1.2.3.256") ||
            kitchen::ui::IsValidIpv4("1.2.3.4:47077") || kitchen::ui::IsValidIpv4("127.001.0.1"))
            throw std::runtime_error("IPv4 validation failed");
        Tap(640, 174);
        Expect("单人开始");
        if (std::getenv("STOVE_TEST_FULLSCREEN")) {
            CheckFullscreenJoin();
            log << "PASS F11, inline IPv4, TCP join, lobby, back and windowed mode" << std::endl;
        }
        Tap(1100, 92);
        Expect("第一单怎么做？");
        Expect("红烧大排");
        Expect("油泼面");
        Expect("南昌炒面");
        Expect("校友套餐");
        const bool music = kitchen::ui::GameAudio::MusicEnabled();
        KeyTap(Key::KEY_M);
        Expect(music ? "音乐：关" : "音乐：开");
        Tap(369, 92);
        Expect(music ? "音乐：开" : "音乐：关");
        Picture("help.png");
        Tap(640, 93);
        Tap(855, 321);
        Picture("autumn.png");
        Tap(855, 193);
        Expect("嘉定校区\n秋谷苑");
        Expect("图书馆夜读");
        Picture("island.png");
        Go(579, 171, "放下");
        Go(1009, 413, "出餐");
        Tap(1009, 413);
        Expect("先把完成的菜品放到餐盘再交付");
        log << "PASS menu, modal, island level" << std::endl;

        Cook(452, 545, "取面坯", 603, 833);
        Plate(579);
        AddGreens(579, 603, 833);
        Use(1009, 413, "出餐");
        Expect("任务完成");
        Expect("230 / 500");
        Picture("night.png");
        log << "PASS Jiading night reading, 180 + 50" << std::endl;

        KeyTap(Key::KEY_P);
        Expect("营业暂停");
        KeyTap(Key::KEY_M);
        Expect(music ? "音乐：关" : "音乐：开");
        Tap(870, 200);
        Expect(music ? "音乐：开" : "音乐：关");
        Picture("pause.png");
        log << "PASS M and both music switches stay synchronized" << std::endl;
        KeyTap(Key::KEY_P);
        Expect("暂停");
        Tap(1190, 685);
        Expect("营业暂停");
        Tap(780, 306);
        Expect("3:30");
        Tap(1190, 685);
        Tap(640, 200);
        Expect("单人开始");
        log << "PASS keyboard pause, resume, restart, menu" << std::endl;

        Tap(855, 193);
        Expect("四平路校区\n学苑食堂");
        Expect("校友返校");
        Picture("spring.png");
        // 先按键移动，再用摇杆移动。检查真实场景中的角色位置是否变化。
        auto* scene = Director::getInstance()->getRunningScene();
        if (!dynamic_cast<kitchen::ui::KitchenScene*>(scene)) throw std::runtime_error("No KitchenScene");
        Press(Key::KEY_A, true);
        for (int i = 0; i < 37; ++i) Frame(1.f / 30);
        Press(Key::KEY_A, false);
        auto* view = Director::getInstance()->getOpenGLView();
        intptr_t id = 1;
        float x = 92, y = 720 - 148;
        view->handleTouchesBegin(1, &id, &x, &y);
        for (int i = 0; i < 12; ++i) Frame(1.f / 30);
        view->handleTouchesEnd(1, &id, &x, &y);
        Expect("取大排");
        KeyTap(Key::KEY_SPACE);
        Expect("大排 · 未切");
        log << "PASS keyboard, joystick, action" << std::endl;
        Tap(640, 536);
        for (int i = 0; i < 14; ++i) Frame(1.f / 30);
        Picture("route.png");
        Go(640, 536, "切配");
        Tap(640, 536);
        Expect("加工中");
        Tap(1193, 96);
        Expect("加工中");
        for (int i = 0; i < 80; ++i) Frame(1.f / 30);
        Expect("取出");
        Tap(640, 536);
        Go(821, 536, "加热");
        Tap(821, 536);
        for (int i = 0; i < 125; ++i) Frame(1.f / 30);
        Expect("取出");
        Picture("stove.png");
        Tap(821, 536);
        Go(583, 166, "放下");
        Tap(583, 166);
        Go(402, 171, "取餐盘");
        Tap(402, 171);
        Go(583, 166, "合并装盘");
        Tap(583, 166);
        Go(837, 171, "出餐");
        Tap(837, 171);
        Expect("100 / 400");
        Picture("served.png");
        log << "PASS tap route, processing, assembly, delivery" << std::endl;
        Cook(271, 536, "取大排", 640, 821);
        Plate(583);
        AddGreens(583, 640, 821);
        Use(837, 171, "出餐");
        Expect("任务完成");
        Expect("350 / 400");
        Picture("mission.png");
        log << "PASS Siping alumni, 100 + 200 + 50" << std::endl;
        Cook(271, 536, "取大排", 640, 821);
        Plate(583);
        Use(837, 171, "出餐");
        Expect("450 / 400");
        // 以游戏允许的最大增量推进，仍通过房间的固定步长逻辑结算。
        for (int i = 0; i < 750; ++i) Frame(0.25f);
        Expect("再来一局");
        Expect("今日目标达成！");
        Expect("校友返校  ·  任务完成，已含 +50 分");
        Picture("finish.png");
        Tap(490, 249);
        Expect("0 / 400");
        Expect("待交付");
        log << "PASS finish, replay" << std::endl;

        // 新手拿错原料可按 E 退回。放下后换另一件，交换时两格都必须保留。
        Use(271, 545, "取大排");
        Expect("放回原箱");
        KeyTap(Key::KEY_E);
        Expect("空手");
        KeyTap(Key::KEY_E);
        Use(550, 356, "暂存");
        Expect("取回");
        Use(361, 545, "取青菜");
        Use(550, 356, "交换");
        Expect("大排 · 未切");
        Press(Key::KEY_SHIFT, true);
        Press(Key::KEY_A, true);
        for (int i = 0; i < 12; ++i) Frame(1.f / 30);
        Press(Key::KEY_A, false);
        Press(Key::KEY_SHIFT, false);
        Frame(1.f / 30);
        Picture("handoff.png");
        Use(271, 545, "放回原箱");
        Use(550, 356, "取回");
        Expect("青菜 · 未切");
        log << "PASS E, return, central counter, swap and Shift" << std::endl;

        // 备菜时直接去拿空盘，等火候到了再从锅中盛菜。
        Use(361, 545, "放回原箱");
        Use(271, 545, "取大排");
        Use(632, 545, "切配");
        for (int i = 0; i < 80; ++i) Frame(1.f / 30);
        Tap(632, 545);
        Use(812, 545, "加热");
        Use(763, 166, "取餐盘");
        Go(812, 545, "直接装盘");
        Tap(812, 545);
        Expect("红烧大排");
        Use(853, 166, "出餐");
        Expect("100 / 400");
        log << "PASS collect hot pork with a plate and serve" << std::endl;
        Director::getInstance()->end();
        Frame();
        return 0;
    } catch (const std::exception& e) {
        log << "FAIL " << e.what() << std::endl;
        if (Director::getInstance()->getRunningScene()) {
            try { Picture("failure.png"); } catch (const std::exception& capture) {
                log << capture.what() << std::endl;
            }
            Director::getInstance()->end();
            Frame();
        }
        return 1;
    }
}
