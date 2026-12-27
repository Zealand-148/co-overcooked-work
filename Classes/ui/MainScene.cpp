#include "MainScene.h"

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
        auto* chef = Sprite::create("chefs.png", cocos2d::Rect(0, seat * 512.f, 256, 256));
        SmoothIcon(chef);
        chef->setPosition({seat ? 137.f : 85.f, seat ? 640.f : 629.f});
        chef->setRotation(seat ? 9.f : -7.f);
        chef->setScale((seat ? 101.f : 118.f) / 256.f);
        ticket->addChild(chef);
    }
    Text(ticket, "灶台小队", 333, 654, 59, theme::Ink)->enableBold();
    Text(ticket, "同 济 大 学    ·    校 园 食 堂", 333, 595, 20, theme::Blue);
    Text(ticket, "选择校区", 42, 523, 24, theme::Ink, TextHAlignment::LEFT)->enableBold();
    note_ = Text(ticket, "", 518, 522, 19, theme::Slate, TextHAlignment::RIGHT);
    const auto make_card = [this, ticket](LevelId id, int i, float y, const std::string& campus) {
        // 关卡时长、目标与任务菜均来自同一份关卡配置，避免菜单与实际计分漂移。
        const KitchenLevel level = BuildLevel(id);
        const Recipe& dish = RecipeBook::Get(level.mission_recipe);
        auto* card = Button::Create("", {40, y}, {480, 110}, [this, id] { SelectLevel(id); });
        ticket->addChild(card);
        cards_[i] = card;
        Icon(card, RecipeIcon(dish.id), 55, 56, 87);
        Text(card, campus + "  ·  " + level.name, 110, 84, 24, Color::WHITE, TextHAlignment::LEFT)->enableBold();
        const std::string detail = std::to_string(static_cast<int>(level.duration_seconds)) + " 秒   /   " +
            std::to_string(level.target_score) + " 分   /   " + std::to_string(level.max_orders) + " 单并行";
        Text(card, detail, 110, 53, 18, theme::Mist, TextHAlignment::LEFT);
        const auto task = level.mission_name + "    " + dish.name + "  +" + std::to_string(kMissionBonus);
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
    ticket->addChild(Button::Create("玩法与菜谱", {290, 55}, {230, 57}, [this] { ShowHelp(); }, theme::Ink));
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

void MainScene::ShowHelp() {
    auto* help = Node::create();
    addChild(help, 20);
    AddModalShield(help);
    Ticket(help, 115, 37, 1050, 646);
    Text(help, "第一单怎么做？", 640, 633, 38, theme::Blue);
    const Art steps[]{Art::PorkChop, Art::Board, Art::Stove, Art::Assembly, Art::Bell};
    const char* captions[]{"取大排", "切配 2.5 秒", "加热 4 秒", "合并餐盘", "交付红烧大排"};
    for (int i = 0; i < 5; ++i) {
        const float x = 240.f + i * 200;
        Icon(help, steps[i], x, 555, 76);
        Text(help, captions[i], x, 497, 22);
        if (i < 4) Text(help, ">", x + 100, 553, 31, theme::Orange);
    }
    Text(help, "点工位走近，再点取放。拿错可退回原箱，备料台可暂存、交换或交给搭档。", 640, 450, 22);
    Text(help, "切好再下锅，满 4 秒可端盘到炉灶直接装盘。满 8 秒烧焦，焦菜送回收桶。", 640, 414, 22);
    Text(help, "也可在装盘台合并空盘和熟食。双拼多 20 秒，放回原盘再加另一份熟食。", 640, 378, 22, theme::Blue);
    // 帮助页与订单共用配方对象。只在此处把所需食材转换成适合手机的短行。
    const auto& recipes = RecipeBook::All();
    const float width = 984.f / recipes.size();
    for (size_t i = 0; i < recipes.size(); ++i) {
        const auto& recipe = recipes[i];
        const float x = 148.f + (i + 0.5f) * width;
        Panel(help, x - width / 2 + 5, 191, width - 10, 153, theme::Mist);
        Icon(help, RecipeIcon(recipe.id), x, 306, 70);
        Text(help, recipe.name, x - 33, 253, 23, theme::Ink)->enableBold();
        Text(help, std::to_string(recipe.points) + " 分", x + 60, 253, 18, theme::Blue);
        std::string ingredients;
        for (const auto& food : recipe.required_foods) {
            if (!ingredients.empty()) ingredients += " + ";
            ingredients += IngredientName(food.ingredient);
        }
        Text(help, ingredients, x, 218, 20, theme::Slate);
    }
    Text(help, "WASD / 方向键移动    Shift 冲刺    E / 空格取放    P 暂停或继续    F11 全屏    M 音乐", 640, 157, 20, theme::Slate);
    AddMusicSwitch(help, {260, 67}, {220, 52});
    help->addChild(Button::Create("明白了", {519, 67}, {242, 60},
        [help] { help->removeFromParent(); }, theme::Orange));
}

}  // namespace kitchen::ui
