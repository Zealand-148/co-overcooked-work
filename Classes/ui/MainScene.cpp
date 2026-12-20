// Design brief (refactoring-ui Workflow B)
// Direction: "同济樱花食堂窗口" — deep Tongji blue stage on the left, warm paper menu
// on the right, sakura pink as the single accent. Campus library silhouette and a
// 1907 clock tower sit behind the 3D chef instead of the old bunting/sunburst.
// Hierarchy: 1) chef + 灶台小队 title, 2) five canteen cards (one filled primary
// "单人开始" per card, quieter teal "双人房间"), 3) version tabs + compare/guide,
// 4) LAN join + disclaimer meta.
// Type scale: 62 title / 30 section / 21 card title / 14-15 body / 12-13 meta.
// Three text colors on light surfaces: ink, muted, accent; on blue: cream, gold,
// pale blue. Colored surfaces never carry gray body text.
// Spacing: 6px card gap, 14-20px card padding; tabs and cards share a 590px left edge.
// All decoration is procedural DrawNode geometry; no bitmap assets required.

#include "MainScene.h"

#include <cmath>
#include <cstdio>

#include "core/KitchenMap.h"
#include "ui/Chef3D.h"
#include "ui/KitchenScene.h"
#include "ui/TongjiTheme.h"
#include "ui/UIScale9Sprite.h"
#include "ui/UIEditBox/UIEditBox.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

void Ellipse(DrawNode* d, Vec2 center, float rx, float ry, Color4F color) {
    Vec2 points[28];
    for (int i = 0; i < 28; ++i) {
        const float a = i * 6.2831853F / 28.F;
        points[i] = center + Vec2(std::cos(a) * rx, std::sin(a) * ry);
    }
    d->drawSolidPoly(points, 28, color);
}

void Petal(DrawNode* d, Vec2 q, float size, Color4F color) {
    d->drawSolidCircle(q, size * .55F, 0, 12, color);
    d->drawTriangle(q + Vec2(-size * .65F, -size * .15F), q + Vec2(size * .65F, -size * .15F),
                    q + Vec2(0, size * .9F), color);
}

void SakuraFlower(DrawNode* d, Vec2 q, float size, Color4F petal, Color4F core) {
    for (int i = 0; i < 5; ++i) {
        const float angle = i * 1.256637F + .35F;
        const Vec2 center = q + Vec2(std::cos(angle), std::sin(angle)) * size * .72F;
        d->drawSolidCircle(center, size * .56F, 0, 18, petal);
    }
    d->drawSolidCircle(q, size * .30F, 0, 12, core);
}

// Campus silhouette: library wing, stepped roof, and the 1907 clock tower right of the hero.
void DrawCampus(DrawNode* d) {
    const Color4F sil = Rgba(Color3B(5, 21, 44), .88F);
    const Color4F sil_far = Rgba(Color3B(8, 30, 58), .82F);
    d->drawSolidRect({0, 0}, {560, 64}, sil);
    d->drawSolidRect({14, 64}, {196, 106}, sil);
    d->drawTriangle({4, 106}, {206, 106}, {105, 132}, sil);
    d->drawSolidRect({352, 64}, {548, 98}, sil);
    d->drawTriangle({344, 98}, {556, 98}, {450, 118}, sil_far);
    // Tower sits between the hero and the menu panel so it stays readable.
    d->drawSolidRect({452, 64}, {510, 178}, sil);
    d->drawSolidRect({444, 178}, {518, 188}, sil);
    d->drawTriangle({442, 188}, {520, 188}, {481, 226}, sil);
    d->drawSolidRect({479, 226}, {483, 244}, sil);
    d->drawSolidCircle({481, 146}, 15, 0, 28, Rgba(kGold, .55F));
    d->drawSolidCircle({481, 146}, 11.5F, 0, 28, sil);
    d->drawSegment({481, 146}, {481, 154}, 2, Rgba(kGold, .9F));
    d->drawSegment({481, 146}, {488, 143}, 2, Rgba(kGold, .9F));
    // Low wing windows.
    for (int i = 0; i < 6; ++i) {
        const float x = 366 + i * 28.F;
        d->drawSolidRect({x, 74}, {x + 12, 88}, Rgba(kGold, .28F));
    }
}

void DrawSakuraTrees(DrawNode* d) {
    const Color4F trunk = Rgba(Color3B(28, 22, 40), .95F);
    const Color4F canopy_a = Rgba(kSakura, .80F);
    const Color4F canopy_b = Rgba(kSakuraDeep, .62F);
    const Color4F canopy_c = Rgba(kSakuraLight, .70F);
    d->drawSolidRect({48, 60}, {62, 136}, trunk);
    d->drawSegment({55, 108}, {32, 138}, 4, trunk);
    d->drawSegment({55, 116}, {82, 146}, 4, trunk);
    d->drawSolidCircle({55, 166}, 38, 0, 36, canopy_b);
    d->drawSolidCircle({26, 148}, 27, 0, 30, canopy_a);
    d->drawSolidCircle({84, 150}, 29, 0, 30, canopy_a);
    d->drawSolidCircle({44, 176}, 20, 0, 24, canopy_c);
    d->drawSolidCircle({72, 172}, 16, 0, 24, canopy_c);
    d->drawSolidRect({122, 60}, {132, 112}, trunk);
    d->drawSegment({127, 96}, {112, 118}, 3, trunk);
    d->drawSegment({127, 100}, {144, 122}, 3, trunk);
    d->drawSolidCircle({127, 138}, 28, 0, 30, canopy_b);
    d->drawSolidCircle({106, 126}, 20, 0, 24, canopy_a);
    d->drawSolidCircle({148, 128}, 20, 0, 24, canopy_a);
    d->drawSolidCircle({130, 148}, 13, 0, 20, canopy_c);
}

std::string VersionTag(LevelId id) {
    return "v" + std::to_string(LevelVersion(id));
}

Color3B VersionColor(LevelId id) {
    switch (LevelVersion(id)) {
        case 1: return kBlue;
        case 2: return kTeal;
        default: return kSakuraDeep;
    }
}

Color3B VersionCardTint(LevelId id) {
    switch (LevelVersion(id)) {
        case 1: return Color3B(255, 249, 238);
        case 2: return Color3B(232, 243, 250);
        default: return Color3B(255, 236, 243);
    }
}

}  // namespace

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
    const auto left = TextHAlignment::LEFT;
    Panel(this, 0, 0, 1280, 720, Rgba(kBlueDeep));

    // ---- Left stage: hero, campus silhouette, sakura trees, falling petals ----
    auto* stage = DrawNode::create();
    addChild(stage, 0);
    stage->drawSolidRect({0, 0}, {560, 720}, Rgba(kBlueDeep));
    stage->drawSolidRect({0, 0}, {560, 190}, Rgba(Color3B(8, 40, 78), 1.F));
    stage->drawSolidCircle({293, 342}, 240, 0, 96, Rgba(kBlue, .62F));
    stage->drawCircle({293, 342}, 252, 0, 96, false, Rgba(kBlueSoft, .55F));
    stage->drawCircle({293, 342}, 300, 0, 96, false, Rgba(kBlueSoft, .22F));
    DrawCampus(stage);
    DrawSakuraTrees(stage);
    // Falling petals, deterministic scatter over the blue stage.
    for (int i = 0; i < 30; ++i) {
        const float x = 18.F + std::fmod(i * 73.37F + 41.F, 520.F);
        const float y = 120.F + std::fmod(i * 127.91F + 17.F, 540.F);
        const float size = 5.F + (i % 4) * 1.4F;
        const float alpha = .22F + (i % 5) * .10F;
        Petal(stage, {x, y}, size, Rgba(i % 3 == 0 ? kSakuraLight : kSakura, alpha));
    }
    SakuraFlower(stage, {486, 640}, 15, Rgba(kSakura, .85F), Rgba(kGold, .9F));
    SakuraFlower(stage, {430, 672}, 9, Rgba(kSakura, .55F), Rgba(kGold, .7F));
    // Stage platform under the chef.
    Ellipse(stage, {293, 188}, 128, 22, Rgba(kNight, .85F));
    Ellipse(stage, {293, 190}, 118, 17, Rgba(kBlue, .95F));
    for (int i = 0; i < 9; ++i) {
        const float a = i * .698F + .3F;
        Petal(stage, {293 + std::cos(a) * 124.F, 189 + std::sin(a) * 19.F}, 5.2F,
              Rgba(kSakura, .85F));
    }

    // ---- Top meta bar ----
    auto* meta = DrawNode::create();
    addChild(meta, 2);
    meta->drawSegment({44, 680}, {540, 680}, 1.2F, Rgba(kGold, .45F));
    Text(this, "TONGJI  ·  1907  ·  同舟共济", 44, 694, 14, kGold, left);
    Text(this, kDisclaimer, 1238, 694, 13, kBluePale, TextHAlignment::RIGHT);

    // ---- Title block ----
    Text(this, "S T O V E   S Q U A D", 293, 650, 15, kGold);
    Text(this, "灶台小队", 293, 600, 62, kCream)->enableBold();
    Text(this, "同舟共济 · 校园食堂营业中", 293, 551, 19, kSakuraLight);

    InstallChefCamera(this);
    hero_ = Chef3D::Create(0);
    if (hero_ != nullptr) {
        hero_->setPosition({293, 292});
        hero_->setScale(5.2F);
        hero_->setScaleZ(5.2F);
        addChild(hero_);
    }
    schedule([this](float dt) {
        if (!dialog_ && hero_ != nullptr) hero_->Pose(dt, Vec2::ZERO, false);
    }, "chef-idle");

    // ---- Left controls ----
    anniversary_button_ = Button::Create("校庆日 1907 · 关", {44, 112}, {238, 44}, [this] {
        anniversary_ = !anniversary_;
        if (anniversary_button_ != nullptr) {
            anniversary_button_->SetText(anniversary_ ? "校庆日 1907 · 开" : "校庆日 1907 · 关");
            anniversary_button_->SetColor(anniversary_ ? kSakuraDeep : Color3B(52, 76, 112));
        }
    }, Color3B(52, 76, 112));
    addChild(anniversary_button_, 6);
    Text(this, "开启后目标 +15% · 订单更快", 294, 134, 13, kBluePale, left);
    addChild(Button::Create("营业指南", {44, 44}, {238, 52}, [this] { ShowHelp(); }, kBlueSoft), 6);
    addChild(Button::Create("版本对比", {296, 44}, {238, 52}, [this] { ShowVersionDialog(); }, kTeal), 6);

    // ---- Right paper panel ----
    Panel(this, 572, 34, 646, 596, Color4F(.02F, .10F, .20F, .60F));
    Panel(this, 564, 44, 646, 596, Rgba(kPaper));
    Text(this, "选择厨房", 590, 604, 30, kInk, left)->enableBold();
    Text(this, "同济菜单 · v1 / v2 / v3", 1184, 606, 14, kMuted, TextHAlignment::RIGHT);

    const std::array<const char*, 4> tab_names{{"全部 5 关", "v1 · 3 关", "v2 · 1 关", "v3 · 1 关"}};
    for (int i = 0; i < 4; ++i) {
        tabs_[i] = Button::Create(tab_names[i], {590.F + i * 148.F, 544}, {142, 34}, [this, i] {
            version_filter_ = i;
            RefreshTabs();
            BuildCards();
        }, i == 0 ? kBlue : kSlate);
        addChild(tabs_[i], 6);
    }
    cards_node_ = Node::create();
    addChild(cards_node_, 5);
    BuildCards();

    addChild(Button::Create("加入或恢复房间", {590, 48}, {250, 42}, [this] { ShowJoinDialog(); },
                            kBlueDeep), 6);
    const auto token = ReadSetting("lan_reconnect_token");
    Text(this, token.empty() ? "同一局域网 · 端口 47077" : "检测到上次联机会话", 856, 69, 13,
         kMuted, left);
}

void MainScene::RefreshTabs() {
    for (int i = 0; i < 4; ++i) {
        if (tabs_[i] != nullptr) tabs_[i]->SetColor(i == version_filter_ ? kBlue : kSlate);
    }
}

void MainScene::BuildCards() {
    if (cards_node_ == nullptr) return;
    cards_node_->removeAllChildren();
    const std::array<LevelId, 5> levels{{LevelId::SunnyKitchen, LevelId::IslandKitchen,
                                         LevelId::NightMarket, LevelId::JiadingCanteen,
                                         LevelId::SakuraCanteen}};
    const std::array<const char*, 5> descriptions{{
        "开放式厨房 · 单岛工作台 · 最多 3 单",
        "双岛绕行 · 两处切配 · 最多 4 单",
        "夜宵档 · 煮面炉与蒸笼 · 最多 4 单",
        "嘉定校区 · 蒸笼 / 煎炸锅 / 豆浆机",
        "樱花季限定 · 青团与樱花糕上架",
    }};
    const auto left = TextHAlignment::LEFT;
    int slot = 0;
    for (size_t i = 0; i < levels.size(); ++i) {
        const LevelId id = levels[i];
        const int version = LevelVersion(id);
        if (version_filter_ != 0 && version_filter_ != version) continue;
        const auto level = BuildLevel(id);
        auto* card = Node::create();
        cards_node_->addChild(card);
        const float top = 534.F - slot * 88.F;
        card->setPosition({590, top - 82.F});
        const Color3B accent = VersionColor(id);
        Panel(card, 0, 0, 594, 82, Rgba(VersionCardTint(id)));
        Panel(card, 0, 0, 6, 82, Rgba(accent));
        char number[8];
        std::snprintf(number, sizeof(number), "%02d", static_cast<int>(id));
        Text(card, std::string(number) + "   " + level.name, 20, 58, 21, kInk, left)->enableBold();
        Panel(card, 200, 49, 38, 18, Rgba(accent));
        Text(card, VersionTag(id), 219, 58, 12, Color3B::WHITE);
        Text(card, descriptions[i], 20, 29, 14, kMuted, left);
        Text(card, std::to_string(static_cast<int>(level.duration_seconds)) + " 秒 · " +
             std::to_string(level.target_score) + " 分", 578, 63, 15, kInk, TextHAlignment::RIGHT);
        Text(card, std::string("最多 ") + std::to_string(level.max_orders) + " 单" +
             (level.spring_season ? " · 樱花季" : " · 校庆日可用"), 578, 42, 13, kMuted,
             TextHAlignment::RIGHT);
        card->addChild(Button::Create("单人开始", {388, 5}, {94, 30},
             [this, id] { Start(id, false); }, kBlue));
        card->addChild(Button::Create("双人房间", {488, 5}, {94, 30},
             [this, id] { Start(id, true); }, kTeal));
        ++slot;
    }
}

void MainScene::CloseDialog() {
    if (dialog_ != nullptr) {
        dialog_->removeFromParent();
        dialog_ = nullptr;
    }
    if (hero_ != nullptr) hero_->setVisible(true);
}

void MainScene::Start(LevelId level, bool coop) {
    Director::getInstance()->replaceScene(KitchenScene::Create(level, coop, "", false, anniversary_));
}

void MainScene::ShowJoinDialog() {
    Node* dialog = Node::create();
    dialog_ = dialog;
    if (hero_ != nullptr) hero_->setVisible(false);
    addChild(dialog, 20);
    AddModalShield(dialog, Color4B(6, 20, 40, 200));
    Panel(dialog, 285, 146, 710, 436, Rgba(kPaper));
    Panel(dialog, 285, 578, 710, 4, Rgba(kSakura));
    Text(dialog, "加入局域网厨房", 640, 531, 34, kInk)->enableBold();
    Text(dialog, "输入房主界面显示的 IPv4 地址；请先让房主创建房间", 640, 482, 20, kMuted);
    Panel(dialog, 375, 367, 530, 66, Color4F::WHITE, Rgba(kBluePale));
    cocos2d::ui::EditBox* address = cocos2d::ui::EditBox::create(
        Size(500, 56), cocos2d::ui::Scale9Sprite::create());
    address->setPosition({640, 400});
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    address->setFontName("Microsoft YaHei");
#else
    address->setFontName("sans-serif");
#endif
    address->setFontSize(28);
    address->setFontColor(kInk);
    address->setPlaceHolder("例如：192.168.1.20");
    address->setPlaceholderFontSize(24);
    address->setMaxLength(45);
    address->setInputMode(cocos2d::ui::EditBox::InputMode::PHONE_NUMBER);
    address->setText(ReadSetting("lan_last_host").c_str());
    dialog->addChild(address, 25);
    Label* feedback = Text(dialog, "", 640, 321, 19, kCoral);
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
    }, kTeal);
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
    }, kBlue);
    dialog->addChild(join, 25);
    Button* close = Button::Create("返回", {555, 160}, {170, 48}, [this] { CloseDialog(); }, kSlate);
    dialog->addChild(close, 25);
}

void MainScene::ShowVersionDialog() {
    Node* dialog = Node::create();
    dialog_ = dialog;
    if (hero_ != nullptr) hero_->setVisible(false);
    addChild(dialog, 20);
    AddModalShield(dialog, Color4B(6, 20, 40, 200));
    Panel(dialog, 100, 60, 1080, 600, Rgba(kPaper));
    Panel(dialog, 100, 656, 1080, 4, Rgba(kSakura));
    Text(dialog, "同济菜单 · 三代并排对比", 640, 626, 30, kInk)->enableBold();
    dialog->addChild(Button::Create("关闭", {1090, 608}, {70, 34}, [this] { CloseDialog(); }, kSlate), 25);

    struct Column {
        const char* title;
        Color3B accent;
        const char* body;
        const char* action;
        int filter;
    };
    // Line breaks are placed by hand at phrase boundaries: the 300 px columns
    // must never split a dish name, an ingredient or a price across two lines.
    const std::array<Column, 3> columns{{
        {"v1 · 学苑 / 西苑 / 夜宵档", kBlue,
         "• 学苑食堂 · 西苑食堂 · 同济夜宵档\n\n"
         "• 5 道基础菜：\n"
         "　学苑番茄汤 100、同济鸡排 140、\n"
         "　同济双蔬 200、学苑沙拉 80、\n"
         "　同济三拼 300\n\n"
         "• 工位：切配台 + 炉灶\n\n"
         "• 夜宵档订单 35 秒、目标 650，节奏最快\n\n"
         "• 「同舟共济 +20%」从 v1 起生效",
         "只看 v1 关卡", 1},
        {"v2 · 嘉定校区食堂", kTeal,
         "• 新增 嘉定校区食堂\n\n"
         "• 4 道招牌菜：\n"
         "　同济大排 180、同济红烧肉 240、\n"
         "　同济大排饭 260、同济鸡排饭 200\n\n"
         "• 新食材：猪排、五花肉、米饭\n\n"
         "• 新工位：腌制台、煎炸锅、炖锅、蒸笼\n\n"
         "• 大排腌制、五花肉切配、米饭蒸制",
         "只看 v2 关卡", 2},
        {"v3 · 樱花食堂（春季限定）", kSakuraDeep,
         "• 新增 樱花食堂 · 春季限定菜单\n\n"
         "• 5 道樱花菜：\n"
         "　同济小笼包 220、葱油拌面 150、\n"
         "　豆浆油条 120、同济青团 160、\n"
         "　樱花糕 180\n\n"
         "• 新食材：面粉、肉馅、面条、葱、\n"
         "　黄豆、糯米粉、豆沙、米粉、樱花\n\n"
         "• 新工位：煮面炉、豆浆机\n\n"
         "• 樱花飘落花瓣；校庆日 1907 目标 +15%",
         "只看 v3 关卡", 3},
    }};
    for (size_t i = 0; i < columns.size(); ++i) {
        const auto& col = columns[i];
        const float x = 128.F + i * 354.F;
        Panel(dialog, x, 556, 324, 42, Rgba(col.accent));
        Text(dialog, col.title, x + 162, 577, 17, Color3B::WHITE)->enableBold();
        TextBlock(dialog, col.body, x + 12, 542, 300, 15, kInk, 22);
        dialog->addChild(Button::Create(col.action, {x + 62, 102}, {200, 42}, [this, filter = col.filter] {
            version_filter_ = filter;
            RefreshTabs();
            BuildCards();
            CloseDialog();
        }, col.accent), 25);
    }
}

void MainScene::ShowHelp() {
    Node* help = Node::create();
    dialog_ = help;
    if (hero_ != nullptr) hero_->setVisible(false);
    addChild(help, 20);
    AddModalShield(help, Color4B(6, 20, 40, 200));
    Panel(help, 90, 46, 1100, 628, Rgba(kPaper));
    Panel(help, 90, 670, 1100, 4, Rgba(kSakura));
    Text(help, "营业指南", 640, 636, 32, kInk)->enableBold();
    Text(help, "同济菜单 · 14 道菜 · 5 个食堂窗口", 640, 608, 15, kMuted);

    // Left column: the full Tongji menu grouped by version.
    Text(help, "v1 · 学苑 / 西苑 / 夜宵档", 126, 580, 17, kBlue, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "学苑番茄汤 100　番茄 → 切配 → 加热\n"
                    "同济鸡排 140　　鸡肉 → 切配 → 加热\n"
                    "同济双蔬 200　　番茄 + 洋葱分别切配加热\n"
                    "学苑沙拉 80　　　番茄 + 洋葱切配（冷菜免加热）\n"
                    "同济三拼 300　　番茄 + 洋葱 + 鸡肉三样齐备",
              126, 564, 500, 15, kInk, 23);
    Text(help, "v2 · 嘉定校区食堂", 126, 442, 17, kTeal, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "同济大排 180　　猪排 → 腌制 → 煎炸\n"
                    "同济红烧肉 240　五花肉 → 切配 → 炖煮\n"
                    "同济大排饭 260　大排 + 米饭（蒸笼）\n"
                    "同济鸡排饭 200　鸡排 + 米饭（蒸笼）",
              126, 426, 500, 15, kInk, 23);
    Text(help, "v3 · 樱花食堂（春季限定）", 126, 326, 17, kSakuraDeep, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "同济小笼包 220　面粉 + 肉馅切配 → 蒸笼\n"
                    "葱油拌面 150　　面条煮面炉 + 葱切配\n"
                    "豆浆油条 120　　黄豆豆浆机 + 面粉切配 → 煎炸\n"
                    "同济青团 160　　糯米粉 + 豆沙 → 蒸笼\n"
                    "樱花糕 180　　　米粉 + 樱花 → 蒸笼",
              126, 310, 500, 15, kInk, 23);
    Text(help, "菜单随版本递增；各关按自己的订单序列轮换出单。", 126, 192, 13, kMuted,
         TextHAlignment::LEFT);
    Text(help, kDisclaimer, 126, 76, 12, kMuted, TextHAlignment::LEFT);

    // Right column: controls, stations, co-op and seasonal rules. Wrapped by hand
    // as well, so "在线", "令牌" and "磨浆 3s" are never split across two lines.
    Text(help, "操作与工位", 660, 580, 17, kBlue, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "WASD / 方向键移动，E / 空格交互，Esc 暂停；手机用摇杆与交互键。\n"
                    "源箱取食材 → 切配台 / 腌制台预处理 → 炉灶 / 煎炸锅 / 炖锅 / 蒸笼 /\n"
                    "煮面炉 / 豆浆机加工 → 装盘台合盘 → 出餐口交付。\n"
                    "切配 2.5s、腌制 3s、加热 4s、煎炸 4.5s、炖煮 6s、\n"
                    "蒸制 5s、煮面 3.5s、磨浆 3s；成品留在热工位 8s 会烧焦。",
              660, 564, 490, 14, kInk, 21);
    Text(help, "同舟共济", 660, 404, 17, kSakuraDeep, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "双人房间中，同一份交付餐盘被两位玩家都经手过（各至少一次），\n"
                    "且双方都在线，交付得分 ×1.2（+20%）。单人模式或断线不触发。",
              660, 388, 490, 14, kInk, 21);
    Text(help, "校庆日 1907 与樱花季", 660, 318, 17, kCoral, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "主菜单开启「校庆日 1907」后，所有关卡目标 +15%、订单时限 ×0.8，\n"
                    "并显示金色边饰。樱花食堂为 v3 春季限定菜单，地面飘落樱花花瓣。",
              660, 302, 490, 14, kInk, 21);
    Text(help, "联机", 660, 232, 17, kBlue, TextHAlignment::LEFT)->enableBold();
    TextBlock(help, "同一 Wi-Fi，一人创建房间，另一人输入房主 IPv4；\n"
                    "断线 60 秒内可凭保存的令牌恢复席位。",
              660, 216, 490, 14, kInk, 21);
    Button* close = Button::Create("明白了", {535, 64}, {210, 46}, [this] { CloseDialog(); }, kBlue);
    help->addChild(close, 25);
}

}  // namespace kitchen::ui
