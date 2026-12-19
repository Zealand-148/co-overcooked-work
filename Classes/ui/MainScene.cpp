#include "MainScene.h"

#include "ui/KitchenScene.h"
#include "ui/Chef3D.h"
#include "core/KitchenMap.h"
#include "ui/UIScale9Sprite.h"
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
    const Color3B pine(25, 65, 61), jade(32, 109, 93), gold(255, 202, 94);
    const Color3B paper(255, 249, 229), muted(94, 86, 69);
    const auto left = TextHAlignment::LEFT;
    Panel(this, 0, 0, 1280, 720, Color4F(pine));
    auto* decor = DrawNode::create();
    addChild(decor);
    for (int i = 0; i < 20; ++i) {
        const float x = i * 64.F;
        const Color4F cloth(i % 2 ? Color3B(214, 78, 47) : paper);
        decor->drawSolidCircle({x + 32, 697}, 32, 0, 32, cloth);
        decor->drawSolidRect({x, 697}, {x + 64, 720}, cloth);
    }
    // Painted sunburst behind the chef.
    const Vec2 center(293, 313);
    for (int i = 0; i < 24; ++i) {
        const float angle = i * .261799F;
        decor->drawTriangle(center, center + Vec2::forAngle(angle) * 215,
                            center + Vec2::forAngle(angle + .116F) * 215, Color4F(1, 1, .7F, .055F));
    }
    decor->drawSolidCircle(center, 170, 0, 96, Color4F(gold));
    decor->drawCircle(center, 181, 0, 96, false, Color4F(gold));
    decor->drawSegment({176, 157}, {410, 157}, 17, Color4F(.4F, .18F, .1F, 1));
    decor->drawSegment({176, 166}, {410, 166}, 14, Color4F(.9F, .55F, .24F, 1));
    Text(this, "S T O V E   /   S Q U A D", 293, 628, 19, gold);
    Text(this, "灶台小队", 293, 566, 72, paper)->enableBold();
    InstallChefCamera(this);
    hero_ = Chef3D::Create(0);
    hero_->setPosition({293, 292});
    hero_->setScale(5.45F);
    hero_->setScaleZ(5.45F);
    addChild(hero_);
    schedule([this](float dt) { if (!dialog_) hero_->Pose(dt, Vec2::ZERO, false); },
             "chef-idle");
    addChild(Button::Create("营业指南", {183, 48}, {220, 58}, [this] { ShowHelp(); }, jade));
    Panel(this, 572, 36, 646, 596, Color4F(.06F, .18F, .17F, 1));
    Panel(this, 564, 44, 646, 596, Color4F(paper));
    Text(this, "选择厨房", 603, 589, 34, pine, left)->enableBold();
    Text(this, "今 日 营 业", 1170, 586, 18, muted, TextHAlignment::RIGHT);
    auto levelCard = [=](LevelId id, float y, const std::string& number, const std::string& description) {
        const auto level = BuildLevel(id);
        auto* card = Node::create();
        addChild(card);
        card->setPosition({603, y});
        const bool sunny = id == LevelId::SunnyKitchen;
        Panel(card, 0, 0, 568, 175, Color4F(sunny ? Color3B(253, 229, 187) : Color3B(208, 232, 213)));
        Text(card, number + "   " + level.name, 20, 141, 28, pine, left)->enableBold();
        Text(card, description, 20, 99, 19, muted, left);
        Text(card, std::to_string(static_cast<int>(level.duration_seconds)) + " 秒   /   " +
             std::to_string(level.target_score) + " 分", 547, 140, 20, pine, TextHAlignment::RIGHT);
        card->addChild(Button::Create("单人开始", {20, 17}, {252, 54},
             [this, id] { Start(id, false); }, Color3B(172, 61, 29)));
        card->addChild(Button::Create("创建双人房间", {296, 17}, {252, 54},
             [this, id] { Start(id, true); }, jade));
    };
    levelCard(LevelId::SunnyKitchen, 362, "01", "开放式厨房   /   单岛工作台   /   最多 3 单");
    levelCard(LevelId::IslandKitchen, 170, "02", "双岛绕行   /   两处切配台   /   最多 4 单");
    addChild(Button::Create("加入或恢复房间", {603, 78}, {249, 59}, [this] { ShowJoinDialog(); }, pine));
    const auto token = ReadSetting("lan_reconnect_token");
    Text(this, token.empty() ? "同一局域网  ·  端口 47077" : "检测到上次联机会话",
         878, 107, 19, muted, left);
}

void MainScene::CloseDialog() {
    dialog_->removeFromParent();
    dialog_ = nullptr;
    hero_->setVisible(true);
}

void MainScene::Start(LevelId level, bool coop) {
    Director::getInstance()->replaceScene(KitchenScene::Create(level, coop));
}

void MainScene::ShowJoinDialog() {
    Node* dialog = Node::create();
    dialog_ = dialog;
    hero_->setVisible(false);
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
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    address->setFontName("Microsoft YaHei");
#else
    address->setFontName("sans-serif");
#endif
    address->setFontSize(29);
    address->setFontColor(Color3B(63, 47, 38));
    address->setPlaceHolder("例如：192.168.1.20");
    address->setPlaceholderFontSize(25);
    address->setMaxLength(45);
    address->setInputMode(cocos2d::ui::EditBox::InputMode::PHONE_NUMBER);
    address->setText(ReadSetting("lan_last_host").c_str());
    dialog->addChild(address, 25);
    Label* feedback = Text(dialog, "", 640, 321, 20, Color3B(188, 68, 53));
    const std::string token = ReadSetting("lan_reconnect_token");
    Button* reconnect = Button::Create("使用保存的令牌恢复", {365, 242}, {280, 62}, [address, feedback] {
        const std::string ip = address->getText();
        if (!IsValidIpv4(ip)) {
            feedback->setString("请输入有效的 IPv4 地址");
            return;
        }
        feedback->setString("正在尝试恢复...");
        SaveSetting("lan_last_host", ip);
        Director::getInstance()->replaceScene(KitchenScene::Create(LevelId::SunnyKitchen, true, ip, true));
    }, Color3B(61, 132, 112));
    dialog->addChild(reconnect, 25);
    if (token.empty()) reconnect->setVisible(false);
    Button* join = Button::Create("作为新伙伴加入", {token.empty() ? 520.F : 675.F, 242}, {240, 62}, [address, feedback] {
        const std::string ip = address->getText();
        if (!IsValidIpv4(ip)) {
            feedback->setString("请输入有效的 IPv4 地址，不能包含域名或端口");
            return;
        }
        feedback->setString("正在连接...");
        SaveSetting("lan_last_host", ip);
        SaveSetting("lan_reconnect_token", "");
        Director::getInstance()->replaceScene(KitchenScene::Create(LevelId::SunnyKitchen, true, ip, false));
    }, Color3B(75, 107, 149));
    dialog->addChild(join, 25);
    Button* close = Button::Create("返回", {555, 160}, {170, 48}, [this] { CloseDialog(); },
                                    Color3B(124, 113, 99));
    dialog->addChild(close, 25);
}

void MainScene::ShowHelp() {
    Node* help = Node::create();
    dialog_ = help;
    hero_->setVisible(false);
    addChild(help, 20);
    AddModalShield(help, Color4B(30, 24, 20, 190));
    Panel(help, 148, 85, 984, 565, Color4F(1.0F, 0.98F, 0.93F, 1));
    Text(help, "营业指南", 640, 601, 38);
    Text(help,
         "电脑用 WASD 或方向键移动，E 或空格交互，Esc 暂停。手机用摇杆和交互键。\n\n"
         "暖心番茄汤 100 分：番茄 → 切配 → 加热 → 放入餐盘 → 出餐\n"
         "香煎鸡排 140 分：鸡肉 → 切配 → 加热 → 放入餐盘 → 出餐\n"
         "田园双蔬 200 分：番茄与洋葱分别切配、加热，再放入同一餐盘\n\n"
         "切菜约 2.5 秒，加热约 4 秒；成品继续留在炉灶会烧焦。\n"
         "订单可同时存在并分别倒计时；同菜订单优先结算剩余时间最少的一张。\n"
         "错单、焦菜、超时订单均不得分，回收桶可清理手中物品。\n\n"
         "联机：同一 Wi-Fi，一人创建房间，另一人输入房主 IPv4；双方准备后房主开始。\n"
         "断线后角色停止移动。点击恢复会话，输入原房主 IP 可恢复席位。",
         190, 373, 21, Color3B(82, 65, 52), TextHAlignment::LEFT);
    Button* close = Button::Create("明白了", {535, 106}, {210, 54}, [this] { CloseDialog(); },
                                   Color3B(177, 95, 60));
    help->addChild(close, 25);
}

}  // namespace kitchen::ui
