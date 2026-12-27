#include "ui/MainScene.h"

#include <algorithm>
#include <cstddef>
#include <new>
#include <utility>

#include "core/Recipe.h"
#include "ui/GameAudio.h"
#include "ui/KitchenScene.h"
#if (CC_TARGET_PLATFORM != CC_PLATFORM_WIN32)
#include "ui/UIEditBox/UIEditBox.h"
#endif

namespace kitchen::ui {

using cocos2d::Color4B;
using cocos2d::Color4F;
using cocos2d::Director;
using cocos2d::DrawNode;
using cocos2d::Node;
using cocos2d::Scene;
using cocos2d::Size;
using cocos2d::Sprite;
using cocos2d::TextHAlignment;
using cocos2d::UserDefault;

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
  if (!Scene::init()) {
    return false;
  }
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
  rule->drawSolidRect({0, 0}, {5, 720}, Color4F(theme::kInk));
  rule->drawSolidRect({40, 560}, {520, 563}, Color4F(theme::kInk));
  rule->drawSolidRect({40, 553}, {520, 554}, Color4F(theme::kInk));
  for (int x = 41; x < 520; x += 16) {
    rule->drawSolidRect({static_cast<float>(x), 137}, {x + 9.f, 139},
                        Color4F(0.36F, 0.44F, 0.45F, 1));
  }
  // 课程演示版的双人标记复用对局里的两名厨师。
  for (int seat : {1, 0}) {
    auto* chef = Sprite::create("pixelchef.png",
                                cocos2d::Rect(0, seat * 627.f, 313.5f, 313.5f));
    chef->setPosition({seat ? 137.f : 85.f, seat ? 640.f : 629.f});
    chef->setRotation(seat ? 9.f : -7.f);
    chef->setScale((seat ? 101.f : 118.f) / 313.5f);
    ticket->addChild(chef);
  }
  Text(ticket, "灶台小队", 333, 654, 59, theme::kInk)->enableBold();
  Text(ticket, "同 济 大 学    ·    校 园 食 堂", 333, 595, 20, theme::kBlue);
  Text(ticket, "选择校区", 42, 523, 24, theme::kInk, TextHAlignment::LEFT)
      ->enableBold();
  note_ = Text(ticket, "", 518, 522, 19, theme::kSlate, TextHAlignment::RIGHT);
  const auto make_card = [this, ticket](LevelId id, int i, float y,
                                        const std::string& campus) {
    // 关卡时长、目标与任务菜均来自同一份关卡配置，避免菜单与实际收款漂移。
    const KitchenLevel level = BuildLevel(id);
    const Recipe& dish = RecipeBook::Get(level.mission_recipe);
    auto* card =
        Button::Create("", {40, y}, {480, 96}, [this, id] { SelectLevel(id); });
    ticket->addChild(card);
    cards_[i] = card;
    Icon(card, RecipeIcon(dish.id), 55, 48, 80);
    Text(card, campus + "  ·  " + level.name, 110, 73, 24, Color::WHITE,
         TextHAlignment::LEFT)
        ->enableBold();
    details_[i] =
        Text(card, "", 110, 46, 18, theme::kMist, TextHAlignment::LEFT);
    tasks_[i] =
        Text(card, "", 110, 19, 19, Color(255, 229, 160), TextHAlignment::LEFT);
    markers_[i] = Text(card, "", 434, 71, 19, theme::kGold);
  };
  make_card(LevelId::SunnyKitchen, 0, 395, "四平路");
  make_card(LevelId::IslandKitchen, 1, 287, "嘉定");
  for (int i = 0; i < 2; ++i) {
    const auto full =
        CampusMenu(i == 0 ? LevelId::SunnyKitchen : LevelId::IslandKitchen);
    menus_[i].assign(full.begin(), full.begin() + 4);
    RefreshCard(i);
  }
  menu_button_ = Button::Create(
      "", {40, 221}, {480, 56}, [this] { ShowMenuDialog(); }, theme::kLake);
  ticket->addChild(menu_button_);
  SelectLevel(LevelId::SunnyKitchen);

  ticket->addChild(Button::Create(
      "单人开始", {40, 149}, {230, 66}, [this] { Start(false); },
      theme::kOrange));
  ticket->addChild(Button::Create(
      "双人建房", {290, 149}, {230, 66}, [this] { Start(true); },
      theme::kLake));
  const bool saved = !UserDefault::getInstance()
                          ->getStringForKey("lan_reconnect_token")
                          .empty();
  ticket->addChild(Button::Create(
      saved ? "加入房间 / 重连" : "加入房间", {40, 54}, {230, 56},
      [this] { ShowJoinDialog(); }, theme::kInk));
  ticket->addChild(Button::Create(
      "玩法与菜谱", {290, 54}, {230, 56}, [this] { ShowRecipeBook(this); },
      theme::kInk));
  Text(ticket, "双人模式需连接同一局域网 · 今日菜单可选 1–4 道", 280, 25, 16,
       theme::kSlate);
}

void MainScene::RefreshCard(int index) {
  const auto campus =
      index == 0 ? LevelId::SunnyKitchen : LevelId::IslandKitchen;
  const auto& menu = menus_[index];
  const auto level = BuildLevel(campus, menu);
  details_[index]->setString(
      std::to_string(static_cast<int>(level.duration_seconds)) + " 秒   /   " +
      std::to_string(level.target_revenue) + " 元   /   " +
      std::to_string(level.max_orders) + " 单   /   " +
      std::to_string(CampusMenu(campus).size()) + " 款可选");
  const bool offered =
      std::find(menu.begin(), menu.end(), level.mission_recipe) != menu.end();
  const auto& dish = RecipeBook::Get(level.mission_recipe);
  tasks_[index]->setString(offered ? level.mission_name + "    " + dish.name +
                                         "  +" + std::to_string(kMissionBonus) +
                                         " 元"
                                   : "选入" + dish.name + "可开启校园任务");
  FitText(tasks_[index], 350.f);
}

void MainScene::SelectLevel(LevelId level) {
  selected_ = level;
  scenery_->removeAllChildren();
  Poster(scenery_, level);
  const auto& menu = menus_[SelectedIndex()];
  const auto selected = BuildLevel(level, menu);
  const bool offered = std::find(menu.begin(), menu.end(),
                                 selected.mission_recipe) != menu.end();
  note_->setString(offered ? "“" + selected.mission_note + "”"
                           : "本局未开启校园任务");
  FitText(note_, 355);
  const bool spring = level == LevelId::SunnyKitchen;
  for (int i = 0; i < 2; ++i) {
    const bool active = (i == 0) == spring;
    cards_[i]->SetFill(active ? theme::kBlue : Color(65, 90, 100));
    markers_[i]->setString(active ? "已选" : "选择");
    markers_[i]->setTextColor(Color4B(active ? theme::kGold : theme::kMist));
  }
  if (menu_button_) {
    menu_button_->SetText(MenuSummary());
  }
}

std::string MainScene::MenuSummary() const {
  const auto& menu = menus_[static_cast<std::size_t>(SelectedIndex())];
  std::string text = "今日菜单 " + std::to_string(menu.size()) + "/4：";
  for (std::size_t i = 0; i < menu.size(); ++i) {
    if (i) {
      text += "、";
    }
    text += RecipeBook::Get(menu[i]).name;
  }
  return text;
}

void MainScene::ShowMenuDialog() {
  if (menu_dialog_) {
    menu_dialog_->removeFromParent();
    menu_dialog_ = nullptr;
  }
  BuildMenuDialog(menus_[static_cast<std::size_t>(SelectedIndex())]);
}

void MainScene::BuildMenuDialog(std::vector<RecipeId> draft) {
  const LevelId id = selected_;
  const bool spring = id == LevelId::SunnyKitchen;
  const auto campus = CampusMenu(id);
  auto* dialog = Node::create();
  addChild(dialog, 21);
  menu_dialog_ = dialog;
  AddModalShield(dialog);
  Ticket(dialog, 190, 88, 900, 570);
  Text(dialog,
       spring ? "选择今日菜单 · 四平路学苑食堂" : "选择今日菜单 · 嘉定秋谷苑",
       640, 610, 34, theme::kBlue)
      ->enableBold();
  const auto preview = BuildLevel(selected_, draft);
  Text(dialog,
       "目标 " + std::to_string(preview.target_revenue) +
           " 元  ·  按菜单增配常用设备，空余台面均可装盘",
       640, 562, 19, theme::kLake);
  auto* feedback = Text(
      dialog,
      "已选 " + std::to_string(draft.size()) + " / 4 道 · 至少 1 道，最多 4 道",
      640, 524, 20, theme::kInk);
  for (std::size_t i = 0; i < campus.size(); ++i) {
    const RecipeId recipe_id = campus[i];
    const Recipe& recipe = RecipeBook::Get(recipe_id);
    const bool chosen =
        std::find(draft.begin(), draft.end(), recipe_id) != draft.end();
    const float x = 236.f + static_cast<float>(i % 2) * 408.f;
    const float y = 440.f - static_cast<float>(i / 2) * 62.f;
    const std::string caption = std::string(chosen ? "✓ " : "") + recipe.name +
                                "    " + std::to_string(recipe.price) + " 元";
    auto* chip = Button::Create(
        caption, {x, y}, {384, 56},
        [this, recipe_id, draft, campus, feedback]() mutable {
          auto next = draft;
          const auto found = std::find(next.begin(), next.end(), recipe_id);
          if (found != next.end()) {
            if (next.size() == 1) {
              feedback->setString("至少保留 1 道菜");
              feedback->setTextColor(Color4B(theme::kRed));
              return;
            }
            next.erase(found);
          } else {
            if (next.size() >= 4) {
              feedback->setString("最多选择 4 道菜，请先取消一道");
              feedback->setTextColor(Color4B(theme::kRed));
              return;
            }
            next.push_back(recipe_id);
          }
          std::sort(next.begin(), next.end(),
                    [&campus](RecipeId a, RecipeId b) {
                      return std::find(campus.begin(), campus.end(), a) <
                             std::find(campus.begin(), campus.end(), b);
                    });
          if (menu_dialog_) {
            menu_dialog_->removeFromParent();
            menu_dialog_ = nullptr;
          }
          BuildMenuDialog(std::move(next));
        },
        chosen ? theme::kOrange : theme::kSlate);
    dialog->addChild(chip);
  }
  dialog->addChild(Button::Create(
      "确认菜单", {430, 150}, {210, 58},
      [this, draft] {
        menus_[SelectedIndex()] = draft;
        RefreshCard(SelectedIndex());
        SelectLevel(selected_);
        if (menu_dialog_) {
          menu_dialog_->removeFromParent();
          menu_dialog_ = nullptr;
        }
      },
      theme::kOrange));
  dialog->addChild(Button::Create(
      "取消", {668, 150}, {190, 58},
      [this] {
        if (menu_dialog_) {
          menu_dialog_->removeFromParent();
          menu_dialog_ = nullptr;
        }
      },
      theme::kSlate));
}

void MainScene::Start(bool coop) {
  Director::getInstance()->replaceScene(KitchenScene::Create(
      selected_, coop, menus_[static_cast<std::size_t>(SelectedIndex())]));
}

void MainScene::ShowJoinDialog() {
  auto* dialog = Node::create();
  addChild(dialog, 20);
  AddModalShield(dialog);
  Ticket(dialog, 273, 117, 734, 486);
  Text(dialog, "加入双人厨房", 640, 544, 38, theme::kBlue);
  Text(dialog, "连接同一 Wi-Fi，输入房主大厅显示的 IPv4 地址", 640, 485, 23,
       theme::kSlate);
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
  auto* address = HostAddressField::create();
#else
  Panel(dialog, 372, 374, 536, 76, theme::kMist);
  auto* address = cocos2d::ui::EditBox::create(
      Size(500, 56), cocos2d::ui::Scale9Sprite::create());
  address->setFontName("Arial");
  address->setFontSize(29);
  address->setFontColor(theme::kInk);
  address->setPlaceHolder("192.168.1.20");
  address->setPlaceholderFontSize(25);
  address->setMaxLength(15);
  address->setInputMode(cocos2d::ui::EditBox::InputMode::SINGLE_LINE);
#endif
  address->setPosition({640, 412});
  auto* prefs = UserDefault::getInstance();
  address->setText(prefs->getStringForKey("lan_last_host").c_str());
  dialog->addChild(address, 10);
  auto* feedback = Text(dialog, "", 640, 341, 20, theme::kRed);
  // 只有 join_ok 通过快照校验后才保存新 IP 与令牌，输错地址不会覆盖原席位。
  const auto connect = [address, feedback](bool restore) {
    const std::string ip = address->getText();
    if (!IsValidIpv4(ip)) {
      feedback->setString("请填四段数字，用英文句点隔开，不含端口");
      return;
    }
    Director::getInstance()->replaceScene(
        KitchenScene::Create(LevelId::SunnyKitchen, true, {}, ip, restore));
  };
  const bool saved = !prefs->getStringForKey("lan_reconnect_token").empty();
  if (saved) {
    dialog->addChild(Button::Create(
        "恢复上次席位", {359, 240}, {270, 64}, [connect] { connect(true); },
        theme::kLake));
  }
  dialog->addChild(Button::Create("作为新伙伴加入",
                                  {saved ? 651.f : 505.f, 240}, {270, 64},
                                  [connect] { connect(false); }));
  dialog->addChild(Button::Create(
      "返回", {545, 149}, {190, 54}, [dialog] { dialog->removeFromParent(); },
      theme::kSlate));
}

void ShowRecipeBook(Node* parent) {
  auto* help = Node::create();
  parent->addChild(help, 20);
  AddModalShield(help);
  Ticket(help, 115, 37, 1050, 646);
  Text(help, "窗口接单  ·  今日菜单", 640, 639, 34, theme::kBlue)->enableBold();
  Text(
      help,
      "空手靠近左侧顾客，按 E 或空格接单。餐票上墙后开始计时，送到出餐口收款。",
      640, 589, 22);
  Text(help,
       "炒锅凑齐两样才开火。蒸笼保温，电饭煲一锅三份。锅边红条耗尽会烧焦。",
       640, 552, 20);
  Text(help, "每局自选 1–4 道。备料台和加号台都能装盘。单点奶茶可直接交付。",
       640, 521, 18, theme::kLake);
  const auto spring = BuildLevel(LevelId::SunnyKitchen).order_sequence;
  const auto autumn = BuildLevel(LevelId::IslandKitchen).order_sequence;
  for (int i = 0; i < 12; ++i) {
    const auto& recipe = RecipeBook::Get(
        i % 2 == 0 ? spring[i / 2] : autumn[i / 2 + (i >= 8 ? 2 : 0)]);
    const float x = 148.f + (i % 2) * 498.f;
    const float y = 449.f - (i / 2) * 57.f;
    Panel(help, x, y, 486, 53, i % 2 ? Color(255, 229, 188) : theme::kMist, 6);
    Icon(help, RecipeIcon(recipe.id), x + 32, y + 27, 53);
    Text(help, recipe.name, x + 69, y + 38, 19, theme::kInk,
         TextHAlignment::LEFT)
        ->enableBold();
    Text(help,
         i % 2    ? "嘉定"
         : i >= 8 ? "两校区"
                  : "四平路",
         x + 258, y + 38, 15, theme::kOrange);
    Text(help, std::to_string(recipe.price) + " 元", x + 441, y + 38, 18,
         theme::kBlue);
    FitText(Text(help, recipe.instructions, x + 69, y + 14, 16, theme::kSlate,
                 TextHAlignment::LEFT),
            403);
  }
  Text(
      help,
      "WASD / 方向键移动    Shift 冲刺    E / 空格取放    P 暂停或继续    F11 全屏    M 音乐",
      640, 139, 18, theme::kSlate);
  AddMusicSwitch(help, {260, 67}, {220, 52});
  help->addChild(Button::Create(
      "明白了", {519, 67}, {242, 60}, [help] { help->removeFromParent(); },
      theme::kOrange));
}

}  // namespace kitchen::ui
