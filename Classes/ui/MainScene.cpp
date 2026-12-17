#include "MainScene.h"

#include "ui/KitchenScene.h"
#include "ui/UIEditBox/UIEditBox.h"

USING_NS_CC;

namespace kitchen::ui {

Scene* MainScene::Create() {
    // Cocos' Scene::create() constructs a plain Scene, so a derived class must
    // allocate its own type or init()/BuildMenu() would never be called.
    MainScene* scene = new (std::nothrow) MainScene();
    if (scene != nullptr && scene->init()) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool MainScene::init() {
    if (!Scene::init()) return false;
    BuildMenu();
    return true;
}

void MainScene::BuildMenu() {
    LayerColor* background = LayerColor::create(Color4B(247, 242, 227, 255), 1280, 720);
    background->setPosition({0, 0});
    addChild(background);
    Panel(this, 0, 565, 1280, 155, Color4F(0.29F, 0.22F, 0.18F, 1));
    Text(this, "灶台小队", 64, 661, 62, Color3B(255, 236, 185), TextHAlignment::LEFT);
    Text(this, "限时餐厅  ·  Cocos2d-x  ·  局域网双人协作", 69, 603, 23,
         Color3B(240, 208, 169), TextHAlignment::LEFT);
    Button* help = Button::Create("玩法说明", {1066, 625}, {160, 58}, [this] { ShowHelp(); },
                                  Color3B(131, 111, 91));
    addChild(help);

    auto make_level = [&](LevelId level, float x, const std::string& title,
                          const std::string& detail, int target, Color3B accent) {
        Node* card = Node::create();
        card->setPosition({x, 144});
        addChild(card);
        Panel(card, 0, 0, 536, 336, Color4F::WHITE, Color4F(0.82F, 0.76F, 0.65F, 1));
        Panel(card, 0, 290, 536, 46, Color4F(accent));
        Text(card, title, 24, 245, 34, Color3B(64, 50, 41), TextHAlignment::LEFT);
        Text(card, detail, 24, 205, 20, Color3B(117, 96, 77), TextHAlignment::LEFT);
        Text(card, "目标 " + std::to_string(target) + " 分 / 多张订单同时倒计时", 24, 163, 21,
             Color3B(117, 96, 77), TextHAlignment::LEFT);
        Button* solo = Button::Create("单人开始", {24, 28}, {228, 70}, [this, level] { Start(level, false); },
                                      Color3B(192, 93, 56));
        card->addChild(solo);
        Button* host = Button::Create("创建双人房间", {280, 28}, {228, 70}, [this, level] { Start(level, true); },
                                      Color3B(57, 127, 115));
        card->addChild(host);
    };
    make_level(LevelId::SunnyKitchen, 62, "01  阳光小厨", "开放厨房 · 熟悉分工与完整加工流程", 400,
               Color3B(202, 119, 71));
    make_level(LevelId::IslandKitchen, 682, "02  环岛餐厅", "中央双岛 · 双切配台 · 更长的双蔬订单", 500,
               Color3B(78, 134, 121));

    Button* join = Button::Create("加入房间 / 恢复会话", {62, 62}, {360, 58}, [this] { ShowJoinDialog(); },
                                   Color3B(75, 107, 149));
    addChild(join);
    const std::string token = UserDefault::getInstance()->getStringForKey("lan_reconnect_token");
    saved_session_label_ = Text(this,
        token.empty() ? "联机：两台手机连接同一 Wi-Fi，端口 47077" : "检测到可恢复会话，点击左侧按钮选择重连或重新加入",
        458, 93, 20, Color3B(102, 87, 73), TextHAlignment::LEFT);
    Text(this, "原创程序化界面 · 无需账号 · 房主保留权威对局", 458, 59, 17,
         Color3B(147, 128, 106), TextHAlignment::LEFT);
}

void MainScene::Start(LevelId level, bool coop) {
    Director::getInstance()->replaceScene(KitchenScene::Create(level, coop));
}

void MainScene::ShowJoinDialog() {
    Node* dialog = Node::create();
    addChild(dialog, 20);
    AddModalShield(dialog, Color4B(30, 24, 20, 190));
    Panel(dialog, 285, 146, 710, 436, Color4F(1.0F, 0.98F, 0.93F, 1));
    Text(dialog, "加入局域网厨房", 640, 531, 38);
    Text(dialog, "输入房主界面显示的 IPv4 地址；请先让房主创建房间", 640, 482, 21,
         Color3B(119, 94, 73));
    Panel(dialog, 375, 367, 530, 66, Color4F::WHITE, Color4F(0.65F, 0.60F, 0.52F, 1));
    cocos2d::ui::EditBox* address = cocos2d::ui::EditBox::create(
        Size(500, 56), cocos2d::ui::Scale9Sprite::create());
    address->setPosition({640, 400});
    address->setFontName("sans-serif");
    address->setFontSize(29);
    address->setFontColor(Color3B(63, 47, 38));
    address->setPlaceHolder("例如：192.168.1.20");
    address->setPlaceholderFontSize(25);
    address->setMaxLength(45);
    address->setInputMode(cocos2d::ui::EditBox::InputMode::PHONE_NUMBER);
    address->setText(UserDefault::getInstance()->getStringForKey("lan_last_host").c_str());
    dialog->addChild(address, 25);
    Label* feedback = Text(dialog, "", 640, 321, 20, Color3B(188, 68, 53));
    const std::string token = UserDefault::getInstance()->getStringForKey("lan_reconnect_token");
    Button* reconnect = Button::Create("使用保存的令牌恢复", {365, 242}, {280, 62}, [address, feedback] {
        const std::string ip = address->getText();
        if (!IsValidIpv4(ip)) {
            feedback->setString("请输入有效的 IPv4 地址");
            return;
        }
        feedback->setString("正在尝试恢复...");
        UserDefault::getInstance()->setStringForKey("lan_last_host", ip);
        Director::getInstance()->replaceScene(KitchenScene::Create(LevelId::SunnyKitchen, true, ip, true));
    }, Color3B(61, 132, 112));
    dialog->addChild(reconnect, 25);
    if (token.empty()) reconnect->setVisible(false);
    Button* join = Button::Create("作为新伙伴加入", {675, 242}, {240, 62}, [address, feedback] {
        const std::string ip = address->getText();
        if (!IsValidIpv4(ip)) {
            feedback->setString("请输入有效的 IPv4 地址，不能包含域名或端口");
            return;
        }
        feedback->setString("正在连接...");
        UserDefault::getInstance()->setStringForKey("lan_last_host", ip);
        UserDefault::getInstance()->setStringForKey("lan_reconnect_token", "");
        Director::getInstance()->replaceScene(KitchenScene::Create(LevelId::SunnyKitchen, true, ip, false));
    }, Color3B(75, 107, 149));
    dialog->addChild(join, 25);
    Button* close = Button::Create("返回", {555, 160}, {170, 48}, [dialog] { dialog->removeFromParent(); },
                                    Color3B(124, 113, 99));
    dialog->addChild(close, 25);
}

void MainScene::ShowHelp() {
    Node* help = Node::create();
    addChild(help, 20);
    AddModalShield(help, Color4B(30, 24, 20, 190));
    Panel(help, 148, 85, 984, 565, Color4F(1.0F, 0.98F, 0.93F, 1));
    Text(help, "营业指南", 640, 601, 38);
    Text(help,
         "操作：左下摇杆移动，右下按钮与最近的可达工位交互。每人最多持有一件物品。\n\n"
         "暖心番茄汤 100 分：番茄 → 切配 → 加热 → 放入餐盘 → 出餐\n"
         "香煎鸡排 140 分：鸡肉 → 切配 → 加热 → 放入餐盘 → 出餐\n"
         "田园双蔬 200 分：番茄与洋葱分别切配、加热，再放入同一餐盘\n\n"
         "切菜约 2.5 秒，加热约 4 秒；成品继续留在炉灶会烧焦。\n"
         "订单可同时存在并分别倒计时；同菜订单优先结算剩余时间最少的一张。\n"
         "错单、焦菜、超时订单均不得分，回收桶可清理手中物品。\n\n"
         "联机：同一 Wi-Fi，一人创建房间，另一人输入房主 IPv4；双方准备后房主开始。\n"
         "断线后角色停止移动。点击恢复会话，输入原房主 IP 可恢复席位。",
         200, 417, 23, Color3B(82, 65, 52), TextHAlignment::LEFT)->setLineHeight(33);
    Button* close = Button::Create("明白了", {535, 106}, {210, 54}, [help] { help->removeFromParent(); },
                                   Color3B(177, 95, 60));
    help->addChild(close, 25);
}

}  // namespace kitchen::ui
