#include "MainScene.h"

#include <algorithm>

#include "ui/KitchenScene.h"
#include "core/Recipe.h"
#include "ui/GameAudio.h"
#if (CC_TARGET_PLATFORM != CC_PLATFORM_WIN32)
#include "ui/UIEditBox/UIEditBox.h"
#endif

USING_NS_CC;

namespace kitchen::ui {

Scene* MainScene::Create() {
    // Scene::create() 只构造基类。自定义工厂确保调用本类的 init，并遵循引擎引用计数。
    auto* scene = new (std::nothrow) MainScene();
    if (scene && scene->init()) {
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
    scenery_ = Node::create();
    addChild(scenery_, -2);
    // 以 720 像素为界，左边是一整张校区版画，右边的餐券独立使用局部坐标。
    auto* ticket = Node::create();
    ticket->setPosition({720, 0});
    addChild(ticket);
    Panel(ticket, 0, 0, 560, 720, Color(255, 246, 219), 0, -1);
    auto* rule = DrawNode::create();
    ticket->addChild(rule);
    rule->drawSolidRect({0, 0}, {5, 720}, Color4F(theme::Ink));
    rule->drawSolidRect({40, 560}, {520, 563}, Color4F(theme::Ink));
    rule->drawSolidRect({40, 553}, {520, 554}, Color4F(theme::Ink));
    for (int x = 41; x < 520; x += 16) {
        rule->drawSolidRect({static_cast<float>(x), 137}, {x + 9.f, 139}, Color4F(0.36F, 0.44F, 0.45F, 1));
    }
    // 课程演示版的双人标记复用对局里的两名厨师。
    for (int seat : {1, 0}) {
        auto* chef = Sprite::create("pixelchef.png", cocos2d::Rect(0, seat * 627.f, 313.5f, 313.5f));
        chef->setPosition({seat ? 137.f : 85.f, seat ? 640.f : 629.f});
        chef->setRotation(seat ? 9.f : -7.f);
        chef->setScale((seat ? 101.f : 118.f) / 313.5f);
        ticket->addChild(chef);
    }
    Text(ticket, "灶台小队", 333, 654, 59, theme::Ink)->enableBold();
    Text(ticket, "同 济 大 学    ·    校 园 食 堂", 333, 595, 20, theme::Blue);
    Text(ticket, "选择校区", 42, 523, 24, theme::Ink, TextHAlignment::LEFT)->enableBold();
    note_ = Text(ticket, "", 518, 522, 19, theme::Slate, TextHAlignment::RIGHT);
    const auto make_card = [this, ticket](LevelId id, int i, float y, const std::string& campus) {
        // 关卡时长、目标与任务菜均来自同一份关卡配置，避免菜单与实际收款漂移。
        const KitchenLevel level = BuildLevel(id);
        const Recipe& dish = RecipeBook::Get(level.mission_recipe);
        auto* card = Button::Create("", {40, y}, {480, 110}, [this, id] { SelectLevel(id); });
        ticket->addChild(card);
        cards_[i] = card;
        Icon(card, RecipeIcon(dish.id), 55, 56, 87);
        Text(card, campus + "  ·  " + level.name, 110, 84, 24, Color::WHITE, TextHAlignment::LEFT)->enableBold();
        const std::string detail = std::to_string(static_cast<int>(level.duration_seconds)) + " 秒   /   " +
            std::to_string(level.target_revenue) + " 元   /   " + std::to_string(level.max_orders) + " 单   /   " +
            std::to_string(level.order_sequence.size()) + " 款";
        Text(card, detail, 110, 53, 18, theme::Mist, TextHAlignment::LEFT);
        const auto task = level.mission_name + "    " + dish.name + "  +" + std::to_string(kMissionBonus) + " 元";
        FitText(Text(card, task, 110, 24, 19, Color(255, 229, 160), TextHAlignment::LEFT), 350.f);
        markers_[i] = Text(card, "", 434, 81, 19, theme::Gold);
    };
    make_card(LevelId::SunnyKitchen, 0, 382, "四平路");
    make_card(LevelId::IslandKitchen, 1, 253, "嘉定");
    SelectLevel(LevelId::SunnyKitchen);

    ticket->addChild(Button::Create("单人开始", {40, 163}, {230, 66}, [this] { Start(false); }, theme::Orange));
    ticket->addChild(Button::Create("双人建房", {290, 163}, {230, 66}, [this] { Start(true); }, theme::Lake));
    const bool saved = !UserDefault::getInstance()->getStringForKey("lan_reconnect_token").empty();
    ticket->addChild(Button::Create(saved ? "加入房间 / 重连" : "加入房间",
        {40, 55}, {230, 57}, [this] { ShowJoinDialog(); }, theme::Ink));
    ticket->addChild(Button::Create("玩法与菜谱", {290, 55}, {230, 57}, [this] { ShowRecipeBook(this); }, theme::Ink));
    Text(ticket, "双人模式需连接同一局域网", 280, 23, 16, theme::Slate);
}

void MainScene::SelectLevel(LevelId level) {
    selected_ = level;
    scenery_->removeAllChildren();
    Poster(scenery_, level);
    note_->setString("“" + BuildLevel(level).mission_note + "”");
    FitText(note_, 355);
    const bool spring = level == LevelId::SunnyKitchen;
    for (int i = 0; i < 2; ++i) {
        const bool active = (i == 0) == spring;
        cards_[i]->SetFill(active ? theme::Blue : Color(65, 90, 100));
        markers_[i]->setString(active ? "已选" : "选择");
        markers_[i]->setTextColor(Color4B(active ? theme::Gold : theme::Mist));
    }
}

void MainScene::Start(bool coop) {
    Director::getInstance()->replaceScene(KitchenScene::Create(selected_, coop));
}

void MainScene::ShowJoinDialog() {
    auto* dialog = Node::create();
    addChild(dialog, 20);
    AddModalShield(dialog);
    Ticket(dialog, 273, 117, 734, 486);
    Text(dialog, "加入双人厨房", 640, 544, 38, theme::Blue);
    Text(dialog, "连接同一 Wi-Fi，输入房主大厅显示的 IPv4 地址", 640, 485, 23, theme::Slate);
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
    auto* address = HostAddressField::create();
#else
    Panel(dialog, 372, 374, 536, 76, theme::Mist);
    auto* address = cocos2d::ui::EditBox::create(Size(500, 56), cocos2d::ui::Scale9Sprite::create());
    address->setFontName("Arial");
    address->setFontSize(29);
    address->setFontColor(theme::Ink);
    address->setPlaceHolder("192.168.1.20");
    address->setPlaceholderFontSize(25);
    address->setMaxLength(15);
    address->setInputMode(cocos2d::ui::EditBox::InputMode::SINGLE_LINE);
#endif
    address->setPosition({640, 412});
    auto* prefs = UserDefault::getInstance();
    address->setText(prefs->getStringForKey("lan_last_host").c_str());
    dialog->addChild(address, 10);
    auto* feedback = Text(dialog, "", 640, 341, 20, theme::Red);
    // 只有 join_ok 通过快照校验后才保存新 IP 与令牌，输错地址不会覆盖原席位。
    const auto connect = [address, feedback](bool restore) {
        const std::string ip = address->getText();
        if (!IsValidIpv4(ip)) {
            feedback->setString("请填四段数字，用英文句点隔开，不含端口");
            return;
        }
        Director::getInstance()->replaceScene(KitchenScene::Create(LevelId::SunnyKitchen, true, ip, restore));
    };
    const bool saved = !prefs->getStringForKey("lan_reconnect_token").empty();
    if (saved) {
        dialog->addChild(Button::Create("恢复上次席位", {359, 240}, {270, 64},
            [connect] { connect(true); }, theme::Lake));
    }
    dialog->addChild(Button::Create("作为新伙伴加入", {saved ? 651.f : 505.f, 240}, {270, 64},
        [connect] { connect(false); }));
    dialog->addChild(Button::Create("返回", {545, 149}, {190, 54},
        [dialog] { dialog->removeFromParent(); }, theme::Slate));
}

void ShowRecipeBook(Node* parent) {
    auto* help = Node::create();
    parent->addChild(help, 20);
    AddModalShield(help);
    Ticket(help, 115, 37, 1050, 646);
    Text(help, "窗口接单  ·  今日菜单", 640, 639, 34, theme::Blue)->enableBold();
    Text(help, "空手靠近左侧顾客，按 E 或空格接单。餐票上墙后开始计时，送到出餐口收款。", 640, 589, 22);
    Text(help, "炒锅凑齐两样才开火。蒸笼保温，电饭煲一锅三份。锅边红条耗尽会烧焦。", 640, 552, 20);
    Text(help, "单点奶茶可直接交付。其他菜先装盘，拼盘时把盘放回装盘台，再放下一份。", 640, 521, 19, theme::Lake);
    const auto spring = BuildLevel(LevelId::SunnyKitchen).order_sequence;
    const auto autumn = BuildLevel(LevelId::IslandKitchen).order_sequence;
    for (int i = 0; i < 12; ++i) {
        const auto& recipe = RecipeBook::Get(i % 2 == 0 ? spring[i / 2] : autumn[i / 2 + (i >= 8 ? 2 : 0)]);
        const float x = 148.f + (i % 2) * 498.f;
        const float y = 449.f - (i / 2) * 57.f;
        Panel(help, x, y, 486, 53, i%2 ? Color(255, 229, 188) : theme::Mist, 6);
        Icon(help, RecipeIcon(recipe.id), x + 32, y + 27, 53);
        Text(help, recipe.name, x + 69, y + 38, 19, theme::Ink, TextHAlignment::LEFT)->enableBold();
        Text(help, i % 2 ? "嘉定" : i >= 8 ? "两校区" : "四平路", x + 258, y + 38, 15, theme::Orange);
        Text(help, std::to_string(recipe.price) + " 元", x + 441, y + 38, 18, theme::Blue);
        FitText(Text(help, recipe.instructions, x + 69, y + 14, 16, theme::Slate, TextHAlignment::LEFT), 403);
    }
    Text(help, "WASD / 方向键移动    Shift 冲刺    E / 空格取放    P 暂停或继续    F11 全屏    M 音乐", 640, 139, 18, theme::Slate);
    AddMusicSwitch(help, {260, 67}, {220, 52});
    help->addChild(Button::Create("明白了", {519, 67}, {242, 60},
        [help] { help->removeFromParent(); }, theme::Orange));
}

}  // namespace kitchen::ui
