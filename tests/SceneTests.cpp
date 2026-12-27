// Windows 可选的图形集成测试。从 Cocos 输入事件进入，不写入会话内部状态。
// 运行需要可用的 OpenGL 环境。截图和测试日志保存到测试程序旁的 Save 目录。
#include "AppDelegate.h"
#include "ui/KitchenScene.h"
#include "ui/GameAudio.h"

#include <chrono>
#include <cstdlib>
#include <thread>
#include <fstream>
#include <filesystem>
#include <stdexcept>

USING_NS_CC;

namespace {

using Key = EventKeyboard::KeyCode;

void Frame(float dt = 1.f / 60) {
    Director::getInstance()->mainLoop(dt);
}

// 只查询可见节点。隐藏弹窗中的同名按钮不能让断言误通过。
bool HasText(Node* root, const std::string& text, bool partial = false) {
    if (!root->isVisible()) return false;
    auto* label = dynamic_cast<Label*>(root);
    if (label && (partial ? label->getString().find(text) != std::string::npos :
                            label->getString() == text)) return true;
    for (auto* child : root->getChildren()) {
        if (HasText(child, text, partial)) return true;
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

// 房主大厅必须给出放行防火墙入口，避免 Windows 默认拦截入站 TCP 47077。
void CheckHostLobby() {
    Tap(1125, 182);
    for (int wait = 0; wait < 200 && !HasText(Director::getInstance()->getRunningScene(), "学苑食堂  ·  双人备餐"); ++wait) {
        Frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Expect("学苑食堂  ·  双人备餐");
    Expect("放行防火墙");
    Tap(640, 202);
    Expect("单人开始");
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
    Tap(640,305);
    auto sync = [&](const std::string& label) {
        for (int i=0; i<150; ++i) {
            host.BroadcastSnapshots();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            Frame();
            if (HasText(Director::getInstance()->getRunningScene(),label)) return;
        }
        Expect(label);
    };
    sync("取消准备");
    if (!room.Apply(0,{"ready",1,0,0,true}).accepted || !room.Apply(0,{"start",2}).accepted)
        throw std::runtime_error("Fullscreen co-op start");
    room.Apply(0,{"move",3,-1,-.26f});
    for (int i=0; i<38; ++i) room.Tick(kFixedStep);
    room.Apply(0,{"move",4,0,0});
    for (int i=0; i<3; ++i) {
        if (!room.Apply(0,{"interact",static_cast<uint64_t>(5+i)}).accepted)
            throw std::runtime_error("Fullscreen host could not take a customer order");
    }
    room.Apply(0,{"move",8,1,-.03f});
    for (int i=0; i<22; ++i) room.Tick(kFixedStep);
    room.Apply(0,{"move",9,0,0});
    sync("待交付");
    Expect("P1"); Expect("P2");
    if (!view->isFullscreen() || IsIconic(view->getWin32Window()))
        throw std::runtime_error("Fullscreen lost while receiving orders");
    // Cocos 4.0 从 (0,0) 读图，非 16:9 全屏时会把留边读入画面。
    KeyTap(Key::KEY_F11);
    glfwPollEvents();
    for (int i=0; i<40; ++i) Frame();
    Picture("partners.png");
    KeyTap(Key::KEY_P);
    sync("营业暂停");
    Tap(640,200);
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

kitchen::KitchenLevel level;
Vec2 StationPoint(int id) {
    for (const auto& s : level.stations)
        if (s.id == id) return {316 + .83f * s.center.x, 80 + .83f * s.center.y};
    throw std::runtime_error("Invalid test station");
}

void TouchStation(int id) {
    auto p = StationPoint(id);
    Tap(p.x,p.y);
}

void At(int id, const std::string& action) {
    const auto p = StationPoint(id);
    Use(p.x,p.y,action);
}

void Wait(float seconds) {
    for (int i=0; i<int(seconds*30)+2; ++i) Frame(1.f/30);
}

void Make(int id, const std::string& verb, float seconds) {
    At(id,verb);
    Expect("加工中");
    Wait(seconds);
    Expect("取出");
    TouchStation(id);
}

void Plate() {
    At(8,"放下");
    At(4,"取餐盘");
    At(8,"合并装盘");
}

// 两个独立的 Cocos 进程通过本机实际网卡地址连接。只操作界面，不改房间状态。
void AwaitLabel(const std::string& text, bool partial = false) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(25);
    while (!HasText(Director::getInstance()->getRunningScene(), text, partial)) {
        if (std::chrono::steady_clock::now() > limit)
            throw std::runtime_error("Timed out waiting for " + text);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        Frame();
    }
}

void CheckLanPair(const std::string& role, std::ostream& log) {
    std::string ip;
    kitchen::ui::ShowLocalIpv4([&](const std::string& address) { ip = address; });
    if (!kitchen::ui::IsValidIpv4(ip) || ip.rfind("127.", 0) == 0)
        throw std::runtime_error("A non-loopback LAN adapter is required");
    level = kitchen::BuildLevel(kitchen::LevelId::SunnyKitchen, {kitchen::RecipeId::MilkTea});
    const std::string target = " / ¥" + std::to_string(level.target_revenue);
    auto operate = [](int station, const std::string& action) {
        TouchStation(station);
        AwaitLabel(action);
        KeyTap(Key::KEY_E);
    };
    if (role == "host") {
        Tap(1033,249);
        Tap(428,468); Tap(836,468); Tap(428,406);
        Tap(428,344); Tap(836,406);
        Tap(535,179);
        Expect("今日菜单 1/4：奶茶");
        Expect("180 秒   /   30 元   /   3 单   /   6 款可选");
        Expect("本局未开启校园任务");
        Tap(1125,182);
        AwaitLabel("伙伴输入 " + ip + " 加入", true);
        log << "PASS host lobby listening on LAN port 47077" << std::endl;
        Tap(488,305);
        AwaitLabel("伙伴   已准备", true);
        Tap(785,305);
        AwaitLabel("暂停");
        operate(19, "接单");
        AwaitLabel("第 2 位同学");
        log << "PASS two ready players, start and accept one order" << std::endl;
        AwaitLabel("营业暂停");
        AwaitLabel("离线");
        AwaitLabel("P2");
        log << "PASS pause from peer, disconnect and rejoin" << std::endl;
        // 由伙伴恢复营业，验证其重连后仍有操作权限。
        AwaitLabel("暂停");
        AwaitLabel("¥6" + target);
        Expect("左侧窗口接单");
        Picture("pair-host.png");
        log << "PASS one sale on host, revenue 6, order removed" << std::endl;
        AwaitLabel("营业暂停");
        Tap(780,306);
        AwaitLabel("学苑食堂  ·  双人备餐");
        AwaitLabel("伙伴   已准备", true);
        AwaitLabel("等待加入", true);
        log << "PASS restart with peer in lobby" << std::endl;
    } else if (role == "guest") {
        Tap(833,92);
        Tap(640,412);
        TypeAddress(ip);
        Tap(640,270);
        AwaitLabel("学苑食堂  ·  双人备餐");
        Expect("今日菜单 · 1 道");
        Expect("茶底箱");
        Expect("饮料机");
        Tap(640,305);
        AwaitLabel("第 2 位同学");
        log << "PASS LAN join, host-selected menu, stations and order" << std::endl;
        operate(20, "取茶底");
        AwaitLabel("放回原箱");
        operate(21, "调饮");
        AwaitLabel("加工中");
        AwaitLabel("取出");
        KeyTap(Key::KEY_E);
        AwaitLabel("配料不符");
        KeyTap(Key::KEY_P);
        AwaitLabel("营业暂停");
        Tap(640,200);
        AwaitLabel("单人开始");
        // 让房主处理 TCP 关闭并显示离线标记。
        for (int i=0; i<30; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            Frame();
        }
        Tap(833,92);
        Expect("恢复上次席位");
        Tap(490,270);
        AwaitLabel("营业暂停");
        KeyTap(Key::KEY_P);
        AwaitLabel("暂停");
        log << "PASS brew tea, disconnect, restore paused seat and resume" << std::endl;
        operate(9, "出餐");
        AwaitLabel("¥6" + target);
        Expect("左侧窗口接单");
        Picture("pair-guest.png");
        log << "PASS serve restored drink, revenue 6, order removed" << std::endl;
        KeyTap(Key::KEY_P);
        AwaitLabel("学苑食堂  ·  双人备餐");
        Expect("今日菜单 · 1 道");
        Expect("¥0" + target);
        Tap(640,305);
        AwaitLabel("取消准备");
        log << "PASS restart preserves menu, resets revenue and allows ready" << std::endl;
    } else {
        throw std::runtime_error("Invalid STOVE_TEST_PAIR role");
    }
}

}  // namespace

int RunSceneTests(AppDelegate& app) {
    // 仓库路径可能含中文：交给 filesystem 按 UTF-8 转成宽字符路径，避免日志静默写不出。
    std::ofstream log(std::filesystem::u8path(FileUtils::getInstance()->getWritablePath() + "scenes.log"));
    try {
        if (!glfwInit()) throw std::runtime_error("GLFW init failed");
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        app.initGLContextAttrs();
        if (!app.applicationDidFinishLaunching()) throw std::runtime_error("Startup failed");
        Frame();
        Frame();
        Expect("单人开始");
        if (const auto* role = std::getenv("STOVE_TEST_PAIR")) {
            CheckLanPair(role,log);
            Director::getInstance()->end();
            Frame();
            return 0;
        }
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
        Tap(1033, 249);
        Expect("选择今日菜单 · 四平路学苑食堂");
        Expect("已选 4 / 4 道 · 至少 1 道，最多 4 道");
        Expect("✓ 红烧大排    12 元");
        Tap(428, 344);
        Expect("最多选择 4 道菜，请先取消一道");
        Tap(763, 179);
        Expect("单人开始");
        log << "PASS daily menu dialog limit and cancel" << std::endl;
        CheckHostLobby();
        log << "PASS host lobby shows firewall helper" << std::endl;
        if (std::getenv("STOVE_TEST_FULLSCREEN")) {
            CheckFullscreenJoin();
            log << "PASS F11, IPv4 editing, TCP join, two chefs, synchronized mission and pause, return" << std::endl;
        }
        Tap(1100, 92);
        Expect("窗口接单  ·  今日菜单");
        Expect("奶茶");
        Expect("烤面包");
        Expect("午茶套餐");
        Expect("大排面包");
        Expect("红烧大排");
        Expect("油泼面");
        Expect("南昌炒面");
        Expect("校友套餐");
        Expect("番茄炒蛋");
        Expect("肉饼蒸蛋");
        Expect("糖醋小排");
        Expect("海苔鸡翅");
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
        level = kitchen::BuildLevel(kitchen::LevelId::IslandKitchen);
        Expect("左侧窗口接单");
        Go(258,365,"接单");
        KeyTap(Key::KEY_E);
        KeyTap(Key::KEY_SPACE);
        TouchStation(19);
        TouchStation(19);
        Expect("单已满");
        Wait(.6f);
        Picture("island.png");
        log << "PASS handoff via customer, E, space and tap, four orders" << std::endl;
        At(9,"出餐");
        Expect("请端上餐盘或拿好奶茶再交付");
        At(34,"取鸡翅");
        Make(11,"改刀",2.5f);
        At(39,"炸翅");
        Wait(2);
        Picture("fryer.png");
        Wait(3);
        TouchStation(39);
        Make(33,"拌海苔",1.5f);
        Plate(); At(9,"出餐");
        Expect("¥13 / ¥55");
        log << "PASS Jiading fried wings with seasoning" << std::endl;
        At(3,"取面坯"); Make(5,"切面",2.5f); Make(14,"煮面",6);
        At(24,"放入配料"); Expect("差烫青菜");
        Picture("wok.png");
        At(2,"取青菜"); Make(5,"切菜",2.5f); Make(14,"烫菜",3); Make(24,"炒面",5);
        Plate(); At(9,"出餐");
        Expect("任务完成");
        Expect("¥28 / ¥55");
        Picture("night.png");
        log << "PASS Nanchang noodles require both cooked ingredients, one subsidy" << std::endl;
        KeyTap(Key::KEY_P);
        Expect("营业暂停");
        KeyTap(Key::KEY_M);
        Expect(music ? "音乐：关" : "音乐：开");
        Tap(870, 200);
        Expect(music ? "音乐：开" : "音乐：关");
        Picture("pause.png");
        Tap(406,200);
        Expect("窗口接单  ·  今日菜单");
        Tap(640,93);
        Expect("营业暂停");
        log << "PASS recipe book during pause" << std::endl;
        log << "PASS M and both music switches stay synchronized" << std::endl;
        KeyTap(Key::KEY_P);
        Expect("暂停");
        Tap(1230, 681);
        Expect("营业暂停");
        Tap(780, 306);
        Expect("3:30");
        Tap(1230, 681);
        Tap(640, 200);
        Expect("单人开始");
        log << "PASS keyboard pause, resume, restart, menu" << std::endl;

        Tap(1033, 249);
        Expect("选择今日菜单 · 四平路学苑食堂");
        Tap(836, 406);
        Expect("已选 3 / 4 道 · 至少 1 道，最多 4 道");
        Tap(428, 344);
        Expect("已选 4 / 4 道 · 至少 1 道，最多 4 道");
        Expect("✓ 奶茶    6 元");
        Tap(535, 179);
        Expect("今日菜单 4/4：红烧大排、番茄炒蛋、校友套餐、奶茶");
        log << "PASS daily menu custom selection and confirm" << std::endl;
        Tap(855, 193);
        Expect("四平路校区\n学苑食堂");
        Expect("校友返校");
        level = kitchen::BuildLevel(kitchen::LevelId::SunnyKitchen,
            {kitchen::RecipeId::BraisedChop, kitchen::RecipeId::TomatoEgg,
             kitchen::RecipeId::AlumniCombo, kitchen::RecipeId::MilkTea});
        Expect("今日菜单 · 4 道");
        Picture("spring.png");
        Go(260,365,"接单");
        KeyTap(Key::KEY_SPACE);
        KeyTap(Key::KEY_E);
        TouchStation(19);
        Wait(.6f);
        Expect("红烧大排");
        Expect("番茄炒蛋");
        Picture("orders.png");
        Go(StationPoint(1).x,StationPoint(1).y,"取大排");
        Press(Key::KEY_S, true);
        for (int i = 0; i < 10; ++i) Frame(1.f / 30);
        Press(Key::KEY_S, false);
        auto* view = Director::getInstance()->getOpenGLView();
        intptr_t id = 1;
        const auto viewport = view->getViewPortRect();
        float x = viewport.origin.x + 81 * view->getScaleX();
        float y = viewport.origin.y + (720 - 124) * view->getScaleY();
        view->handleTouchesBegin(1, &id, &x, &y);
        for (int i = 0; i < 17; ++i) Frame(1.f / 30);
        view->handleTouchesEnd(1, &id, &x, &y);
        Expect("取大排");
        KeyTap(Key::KEY_SPACE);
        Expect("大排");
        log << "PASS keyboard, joystick, action" << std::endl;
        At(5,"拍松");
        Tap(1193,34); Expect("加工中");
        Wait(2.5f); TouchStation(5);
        At(6,"煎制");
        At(17,"取餐盘");
        Wait(4);
        At(6,"直接装盘");
        At(9,"出餐");
        Expect("¥12 / ¥40");
        log << "PASS collect pork directly with a plate" << std::endl;
        At(34,"取番茄"); Make(5,"切块",2.5f);
        At(24,"放入配料"); Expect("差蛋液");
        At(35,"取鸡蛋"); Make(26,"打蛋",1.5f);
        Make(24,"合炒",4.5f);
        Plate(); At(9,"出餐");
        Expect("¥21 / ¥40");
        log << "PASS tomato and egg stir fry" << std::endl;
        At(36,"取大米"); At(37,"蒸饭");
        At(2,"取青菜"); Make(5,"切菜",2.5f); Make(14,"烫菜",3);
        At(15,"暂存"); At(17,"取餐盘"); At(15,"合并装盘");
        log << "PASS assemble food on the wooden island counter" << std::endl;
        At(37,"直接装盘"); Expect("剩 2 份饭"); Expect("校友套餐 2/3");
        Picture("rice.png");
        At(10,"放下");
        At(1,"取大排"); Make(5,"拍松",2.5f); Make(6,"煎制",4);
        At(10,"合并装盘"); At(9,"出餐");
        Expect("任务完成"); Expect("¥41 / ¥40");
        Picture("mission.png");
        log << "PASS three-part alumni combo and 3-portion rice cooker" << std::endl;
        At(19,"接单"); TouchStation(19); TouchStation(19);
        At(20,"取茶底"); Make(21,"调饮",3); At(9,"出餐"); Expect("¥47 / ¥40");
        log << "PASS brewed milk tea from the selected daily menu" << std::endl;
        for (int i=0; i<900 && !HasText(Director::getInstance()->getRunningScene(),"再来一局"); ++i) Frame(.25f);
        Expect("今日目标达成！");
        Expect("校友返校  ·  任务完成，已含补贴 +5 元");
        Picture("result.png");
        Tap(490,249);
        Expect("¥0 / ¥40"); Expect("左侧窗口接单");
        At(1,"取大排"); Expect("放回原箱");
        KeyTap(Key::KEY_E); Expect("空手");
        KeyTap(Key::KEY_E); At(15,"暂存"); Expect("取回");
        Press(Key::KEY_SHIFT, true);
        At(2,"取青菜"); At(15,"交换"); Expect("大排");
        Press(Key::KEY_SHIFT, false);
        Picture("handoff.png");
        log << "PASS revenue, restart, staging and exchange" << std::endl;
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
