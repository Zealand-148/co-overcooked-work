#include "ui/KitchenScene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <new>
#include <stdexcept>
#include <utility>

#include "core/Recipe.h"
#include "ui/GameAudio.h"
#include "ui/MainScene.h"

namespace kitchen::ui {

using cocos2d::Color4B;
using cocos2d::Color4F;
using cocos2d::Director;
using cocos2d::DrawNode;
using cocos2d::Event;
using cocos2d::EventListenerKeyboard;
using cocos2d::EventListenerTouchOneByOne;
using cocos2d::Label;
using cocos2d::Node;
using cocos2d::ScaleTo;
using cocos2d::Scene;
using cocos2d::Sequence;
using cocos2d::Touch;
using cocos2d::UserDefault;

namespace {

const Vec2 kStickCenter(81, 79);
constexpr float kThrow = 42.f;
constexpr float kDeadZone = 8.f;

std::string FormatTime(float seconds) {
  const int whole = std::max(0, static_cast<int>(std::ceil(seconds)));
  return std::to_string(whole / 60) + ":" + (whole % 60 < 10 ? "0" : "") +
         std::to_string(whole % 60);
}

// 文案只解释操作意图。是否允许执行、能否收款仍由 GameSession 校验。
std::string ActionCaption(const Station* station, const Player& player,
                          const std::vector<RecipeId>& menu) {
  if (!station) {
    return "交互";
  }
  const Item* hand = player.held_item ? &*player.held_item : nullptr;
  const auto source = Supply(station->type);
  if (source != Ingredient::None) {
    if (!hand) {
      return "取" + IngredientName(source);
    }
    if (hand->kind == ItemKind::Food && hand->ingredient == source) {
      return "放回原箱";
    }
    return "手中有物";
  }
  switch (station->type) {
    case StationType::Customer:
      return hand ? "请先空手" : "接单";
    case StationType::PlateSource:
      if (!hand) {
        return "取餐盘";
      }
      return hand->kind == ItemKind::Plate && hand->foods.empty() ? "归还空盘"
                                                                  : "手中有物";
    case StationType::Staging:
    case StationType::Assembly:
      if (!hand) {
        return station->item ? "取回" : "空台";
      }
      if (!station->item) {
        return station->type == StationType::Staging ? "暂存" : "放下";
      }
      switch (PlanPlateAction(*hand, *station, menu)) {
        case PlateAction::Merge:
          return "合并装盘";
        case PlateAction::Exchange:
          return "交换";
        default:
          return "无法装盘";
      }
    case StationType::Trash:
      return "丢弃";
    case StationType::Serving:
      return "出餐";
    default:
      break;
  }
  if (station->IsProcessing()) {
    return "加工中";
  }
  if (station->item && !hand) {
    return station->item->IsBurnt() ? "取走焦菜" : "取出";
  }
  if (!hand) {
    return "放入食材";
  }
  if (hand->kind == ItemKind::Plate) {
    if (!station->item) {
      return "需要食材";
    }
    if (station->item->IsBurnt()) {
      return "请先空手";
    }
    return PlanPlateAction(*hand, *station, menu) == PlateAction::Merge
               ? "直接装盘"
               : "无法装盘";
  }
  const auto food = hand->ingredient;
  const auto* rule =
      station->item
          ? FindProcess(station->type, station->item->ingredient, food)
          : FindProcess(station->type, food);
  if (rule) {
    return rule->verb;
  }
  if (station->item) {
    return "已占用";
  }
  return MissingInput(station->type, food) != Ingredient::None ? "放入配料"
                                                               : "配料不符";
}

bool HasOrder(const GameSnapshot& state, RecipeId id) {
  return std::any_of(state.orders.begin(), state.orders.end(),
                     [id](const Order& order) {
                       return order.recipe == id && order.remaining_seconds > 0;
                     });
}

std::string NextStep(const Player& player, const GameSnapshot& state) {
  using I = Ingredient;
  const auto& hand = player.held_item;
  const bool spring = state.level_id == LevelId::SunnyKitchen;
  if (!hand) {
    for (const auto& s : state.stations) {
      const auto* rule = CurrentProcess(s);
      if (s.portions && rule && rule->grace) {
        return StationName(s.type) + "已做好，红条走完前取出";
      }
    }
    if (state.orders.empty()) {
      return "去左侧接单口，空手按 E / 空格接单";
    }
    for (const auto& s : state.stations) {
      if (!s.item || s.portions || s.IsProcessing()) {
        continue;
      }
      auto missing = MissingInput(s.type, s.item->ingredient);
      if (missing != I::None) {
        return StationName(s.type) + "还差" + IngredientName(missing);
      }
    }
    for (const auto& s : state.stations) {
      if (!s.item || !CurrentProcess(s)) {
        continue;
      }
      return StationName(s.type) +
             (s.portions ? "已完成，按 E 取出" : "加工中，可以先备其他食材");
    }
    const auto& recipe = RecipeBook::Get(state.orders.front().recipe);
    return recipe.name + " · " + recipe.instructions;
  }
  if (hand->IsBurnt()) {
    return "焦物不可交付，去右下角回收桶清空";
  }
  for (const auto& o : state.orders) {
    if (RecipeBook::Matches(*hand, o.recipe)) {
      return "送到左侧出餐口，按 E 收款";
    }
  }
  if (hand->kind == ItemKind::Plate) {
    if (hand->foods.empty()) {
      return "把空盘放到平台上再取食材；也可直接端盘去灶台接成品";
    }
    for (const auto& o : state.orders) {
      if (!RecipeBook::Fits(*hand, o.recipe)) {
        continue;
      }
      for (const auto& part : RecipeBook::Get(o.recipe).required_foods) {
        if (std::none_of(hand->foods.begin(), hand->foods.end(),
                         [&](const Item& f) {
                           return f.ingredient == part.ingredient;
                         })) {
          return "把餐盘放到平台上，再加入" + IngredientName(part.ingredient);
        }
      }
    }
    return "检查订单，或先将餐盘暂存在任意平台";
  }
  switch (hand->ingredient) {
    case I::Dough:
      return "面坯直接进烤箱做面包，做面条先去切配台";
    case I::Boiled:
      return spring ? "到调味台泼油" : "放入炒锅，配烫青菜合炒";
    case I::Blanched:
      return spring ? "和米饭、熟大排合盘" : "放入炒锅，配熟面合炒";
    case I::BeatenEgg:
      return spring ? "送到炒锅，加番茄块" : "送到调理台，加肉糜";
    case I::Egg:
      return spring ? "调理台打蛋" : "调理台加肉糜搅匀";
    case I::MilkTea:
      return "单点可直接送，午茶套餐需和面包合盘";
    default:
      break;
  }
  for (const auto& p : Processes()) {
    if (hand->ingredient == p.first) {
      return "去" + StationName(p.station) +
             (p.second == I::None ? "" : "加" + IngredientName(p.second)) +
             p.verb;
    }
  }
  return "把熟食放到任意平台，再拿餐盘合并";
}

}  // namespace

Scene* KitchenScene::Create(LevelId level, bool coop,
                            const std::vector<RecipeId>& menu,
                            const std::string& host, bool reconnect) {
  auto* scene = new (std::nothrow) KitchenScene();
  if (!scene) {
    return nullptr;
  }
  // 每次创建独立的场景配置，避免同时切换场景时写同一个全局请求。
  scene->requested_level_ = level;
  scene->requested_menu_ = menu;
  scene->mode_ = !coop          ? PlayMode::Solo
                 : host.empty() ? PlayMode::Host
                                : PlayMode::Guest;
  scene->host_address_ = host;
  if (reconnect) {
    scene->token_ =
        UserDefault::getInstance()->getStringForKey("lan_reconnect_token");
  }
  if (scene->init()) {
    scene->autorelease();
    return scene;
  }
  delete scene;
  return nullptr;
}

bool KitchenScene::init() {
  if (!Scene::init()) {
    return false;
  }
  BuildInterface();
  BindInput();
  StartRuntime();
  scheduleUpdate();
  return true;
}

void KitchenScene::StartRuntime() {
  if (mode_ == PlayMode::Guest) {
    ConnectGuest();
    return;
  }
  room_ = std::make_unique<RoomController>(
      requested_level_, mode_ == PlayMode::Host, requested_menu_);
  if (mode_ == PlayMode::Solo) {
    Send("start");
    return;
  }
  ShowLocalIpv4([this](const std::string& ip) { local_ip_ = ip; });
  // 房主端由传输层分发消息，授权和同步集中在 RoomController，不从线程触碰节点。
  const bool started = transport_.StartHost(
      kDefaultPort,
      [this](const std::string& name, const std::string& token) {
        return room_->Join(name, token);
      },
      [this](int id, const Command& command) {
        const ActionResult result = room_->Apply(id, command);
        return Json{{"protocol", kProtocolVersion},
                    {"type", "ack"},
                    {"sequence", command.sequence},
                    {"accepted", result.accepted},
                    {"code", static_cast<int>(result.code)},
                    {"message", result.message}};
      },
      [this](int id) { room_->MarkConnected(id, false); },
      [this] { return room_->SnapshotMessage(); },
      [this](const std::string& error) { OnTransportError(error); });
  if (!started) {
    error_ = "建房失败，请检查端口 47077 后返回菜单重试";
  }
  snapshot_ = room_->Snapshot();
  RefreshView();
}

void KitchenScene::ConnectGuest() {
  if (connecting_) {
    return;
  }
  transport_.Stop();
  {
    // 上一个连接的迟到消息不能污染新会话。
    std::lock_guard<std::mutex> lock(queue_mutex_);
    network_messages_.clear();
    transport_errors_.clear();
  }
  connected_ = false;
  connecting_ = true;
  latency_ms_ = -1;
  error_.clear();
  ResetInput();
  RefreshNetworkStatus();
  transport_.StartClient(
      host_address_, kDefaultPort, token_, "伙伴",
      [this](const Json& value) {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        if (network_messages_.size() >= 64) {
          network_messages_.pop_front();
        }
        network_messages_.push_back(value);
      },
      [this](const std::string& error) { OnTransportError(error); });
}

void KitchenScene::BuildInterface() {
  board_.Attach(this);
  const Color kNavy(33, 44, 72);
  Panel(this, 1069, 642, 204, 69, theme::kGold, 7, 2);
  Panel(this, 1071, 644, 200, 65, kNavy, 6, 2);
  revenue_label_ = Text(this, "", 1136, 691, 20, theme::kGold);
  revenue_label_->enableBold();
  time_label_ = Text(this, "--:--", 1136, 659, 25, Color::WHITE);
  pause_button_ = Button::Create(
      "暂停", {1202, 651}, {61, 51}, [this] { Send("pause", true); },
      theme::kSlate);
  addChild(pause_button_, 6);
  mission_card_ = Node::create();
  mission_card_->setPosition({956, 574});
  addChild(mission_card_, 2);
  Panel(this, 318, 0, 962, 74, kNavy, 0, 2);
  Panel(this, 318, 72, 962, 2, theme::kGold, 0, 2);
  role_label_ = Text(this, "", 392, 52, 16, theme::kMist);
  held_label_ = Text(this, "", 392, 22, 19, theme::kGold);
  network_label_ = Text(this, "", 416, 597, 15, Color::WHITE);
  Panel(this, 353, mode_ == PlayMode::Solo ? 575.0F : 565.0F, 126,
        mode_ == PlayMode::Solo ? 44.0F : 64.0F, kNavy, 6, 2)
      ->setOpacity(213);
  Panel(this, 462, 10, 2, 52, theme::kSlate, 0, 2);
  Text(this, "Shift  冲刺", 1044, 49, 17, theme::kPaper);
  Panel(this, 989, 19, 111, 10, theme::kSlate, 4, 2);
  stamina_ = DrawNode::create();
  addChild(stamina_, 3);
  hint_label_ = Text(this, "", 719, 50, 20, theme::kGold);
  event_label_ = Text(this, "", 719, 21, 16, theme::kMist);
  action_button_ = Button::Create(
      "交互", {1124, 12}, {140, 51},
      [this] {
        if (CanPlay()) {
          Send("interact");
        }
      },
      theme::kOrange);
  addChild(action_button_, 6);
  // 单独的连接遮罩可以覆盖大厅、暂停与结算，也支持首次连接失败后立即返回。
  connection_ = Node::create();
  addChild(connection_, 30);
  connection_->setVisible(false);
  AddModalShield(connection_);
  Ticket(connection_, 276, 175, 728, 370);
  connection_title_ = Text(connection_, "", 640, 475, 35, theme::kBlue);
  connection_detail_ = Text(connection_, "", 640, 374, 23);
  reconnect_button_ = Button::Create(
      "重试", {369, 230}, {254, 65}, [this] { ConnectGuest(); }, theme::kLake);
  connection_->addChild(reconnect_button_);
  connection_->addChild(Button::Create(
      "返回菜单", {657, 230}, {254, 65}, [this] { ReturnToMenu(); },
      theme::kSlate));
  notice_ = Text(this, "", 640, 94, 22, theme::kGold);
  notice_->setLocalZOrder(35);
  notice_->setVisible(false);
}

void KitchenScene::BuildMissionCard(const KitchenLevel& level) {
  // 图标、菜名与食材直接读取关卡和菜谱，避免将具体任务写死在界面里。
  mission_card_->removeAllChildren();
  const auto& recipe = RecipeBook::Get(level.mission_recipe);
  Panel(mission_card_, 0, 0, 283, 49, Color(93, 57, 42), 5);
  Panel(mission_card_, 2, 2, 279, 45, theme::kPaper, 4);
  Icon(mission_card_, RecipeIcon(level.mission_recipe), 29, 25, 49);
  Text(mission_card_, level.mission_name, 111, 35, 16, theme::kInk);
  Text(mission_card_,
       recipe.name + "  +" + std::to_string(kMissionBonus) + " 元", 111, 15, 15,
       theme::kOrange);
  mission_stamp_node_ = Node::create();
  mission_stamp_node_->setPosition({225, 25});
  mission_stamp_node_->setRotation(-6.f);
  mission_card_->addChild(mission_stamp_node_, 1);
  mission_stamp_ = DrawNode::create();
  mission_stamp_node_->addChild(mission_stamp_);
  mission_status_ = Text(mission_stamp_node_, "", 0, 0, 19, theme::kSlate);
}

void KitchenScene::RefreshMission(const GameSnapshot& state) {
  // 任务菜可能因超时暂时消失，等它补单后仍可领奖。重连、重开沿用同一条刷新路径。
  const bool active = state.phase != Phase::Finished &&
                      HasOrder(state, rendered_level_->mission_recipe);
  const char* status = state.mission_completed          ? "任务完成"
                       : state.phase == Phase::Finished ? "未完成"
                       : active                         ? "待交付"
                                                        : "等候来单";
  if (mission_status_->getString() == status) {
    return;
  }
  const bool just_completed =
      state.mission_completed && mission_status_->getString() != status;
  const Color color = state.mission_completed ? theme::kRed
                      : active                ? theme::kBlue
                                              : theme::kSlate;
  mission_stamp_->clear();
  // 外圈朱红、内圈纸色，像盖在任务卡上的印章，而不是普通状态胶囊。
  RoundRect(mission_stamp_, -57.5F, -21.0F, 115, 42, 20, Color4F(color));
  RoundRect(mission_stamp_, -54.5F, -18.0F, 109, 36, 17,
            Color4F(theme::kPaper));
  mission_status_->setString(status);
  mission_status_->setTextColor(Color4B(color));
  FitText(mission_status_, 101);
  mission_stamp_node_->stopAllActions();
  mission_stamp_node_->setScale(.85f);
  mission_stamp_node_->setRotation(state.mission_completed ? -8.f : -6.f);
  if (just_completed) {
    mission_stamp_node_->runAction(Sequence::create(
        ScaleTo::create(0.10F, 1.18F), ScaleTo::create(0.10F, 0.96F),
        ScaleTo::create(0.06F, .85F), nullptr));
  }
}

bool KitchenScene::CanPlay() const {
  return snapshot_ && rendered_level_ &&
         rendered_level_->id == snapshot_->level_id &&
         snapshot_->phase == Phase::Playing && connected_;
}

void KitchenScene::BindInput() {
  auto* base = DrawNode::create();
  base->drawSolidCircle(kStickCenter, 66, 0, 64,
                        Color4F(0.04F, 0.18F, 0.31F, 0.58F));
  base->drawCircle(kStickCenter, 61, 0, 64, false, Color4F(theme::kMist));
  for (const Vec2 v : {Vec2(1, 0), Vec2(-1, 0), Vec2(0, 1), Vec2(0, -1)}) {
    base->drawSolidCircle(kStickCenter + v * 53, 4, 0, 12,
                          Color4F(theme::kGold));
  }
  addChild(base, 6);
  stick_ = DrawNode::create();
  stick_->drawSolidCircle({0, -3}, 28, 0, 40, Color4F(theme::kInk));
  stick_->drawSolidCircle(Vec2::ZERO, 28, 0, 40, Color4F(theme::kPaper));
  stick_->drawSolidCircle(Vec2::ZERO, 23, 0, 40, Color4F(theme::kBlue));
  stick_->setPosition(kStickCenter);
  addChild(stick_, 7);

  // 只认按下摇杆的手指，另一只手可同时点交互。按下立即响应，无需先拖一帧。
  auto* joystick = EventListenerTouchOneByOne::create();
  joystick->setSwallowTouches(true);
  joystick->onTouchBegan = [this](Touch* t, Event*) {
    if (!CanPlay() || finger_ >= 0 ||
        t->getLocation().distance(kStickCenter) > 76) {
      return false;
    }
    CancelRoute();
    finger_ = t->getID();
    SetStick(t->getLocation());
    SendMovement(direction_, true);
    return true;
  };
  joystick->onTouchMoved = [this](Touch* t, Event*) {
    if (finger_ == t->getID()) {
      SetStick(t->getLocation());
    }
  };
  auto stop = [this](Touch* t, Event*) {
    if (finger_ != t->getID()) {
      return;
    }
    finger_ = -1;
    ApplyKeys();
  };
  joystick->onTouchEnded = stop;
  joystick->onTouchCancelled = stop;
  _eventDispatcher->addEventListenerWithSceneGraphPriority(joystick, base);

  // 用松手位置确认一次轻点。拖动经过工位、同时操作摇杆、暂停时均不触发。
  auto* tap = EventListenerTouchOneByOne::create();
  tap->setSwallowTouches(true);
  tap->onTouchBegan = [this](Touch* t, Event*) {
    return CanPlay() && finger_ == -1 &&
           board_.StationAt(t->getLocation(), snapshot_->stations) >= 0;
  };
  tap->onTouchEnded = [this](Touch* t, Event*) {
    if (!CanPlay() || finger_ >= 0 ||
        t->getStartLocation().distance(t->getLocation()) > 25) {
      return;
    }
    const int id = board_.StationAt(t->getLocation(), snapshot_->stations);
    if (id >= 0 &&
        id == board_.StationAt(t->getStartLocation(), snapshot_->stations)) {
      ChooseStation(id);
    }
  };
  _eventDispatcher->addEventListenerWithSceneGraphPriority(tap, this);

  auto* keyboard = EventListenerKeyboard::create();
  keyboard->onKeyPressed = [this](Key key, Event*) {
    if (!connected_ || !snapshot_ || !keys_.insert(key).second) {
      return;
    }
    if (key == Key::KEY_P || key == Key::KEY_CAPITAL_P ||
        key == Key::KEY_ESCAPE) {
      if (CanPlay() || snapshot_->phase == Phase::Paused) {
        Send("pause", CanPlay());
      }
    } else if (CanPlay() && (key == Key::KEY_SPACE || key == Key::KEY_E ||
                             key == Key::KEY_CAPITAL_E)) {
      Send("interact");
    } else if (CanPlay() && finger_ == -1) {
      ApplyKeys();
    }
  };
  keyboard->onKeyReleased = [this](Key key, Event*) {
    if (keys_.erase(key) && CanPlay() && finger_ == -1) {
      ApplyKeys();
    }
  };
  _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
}

void KitchenScene::ApplyKeys() {
  const auto down = [this](Key arrow, Key letter, Key capital) {
    return (keys_.count(arrow) || keys_.count(letter) || keys_.count(capital))
               ? 1.f
               : 0.f;
  };
  const float x = down(Key::KEY_RIGHT_ARROW, Key::KEY_D, Key::KEY_CAPITAL_D) -
                  down(Key::KEY_LEFT_ARROW, Key::KEY_A, Key::KEY_CAPITAL_A);
  const float y = down(Key::KEY_UP_ARROW, Key::KEY_W, Key::KEY_CAPITAL_W) -
                  down(Key::KEY_DOWN_ARROW, Key::KEY_S, Key::KEY_CAPITAL_S);
  if (!route_.empty() && x == 0 && y == 0) {
    return;
  }
  CancelRoute();
  direction_ = Vec2(x, y).getNormalized();
  stick_->setPosition(kStickCenter + direction_ * kThrow);
  SendMovement(direction_, true);
}

void KitchenScene::SetStick(const Vec2& location) {
  const Vec2 delta = location - kStickCenter;
  // 中央小范围滤除抖动，死区之外连续变速。松手/回中直接发送停止，不等节流。
  const float speed =
      std::clamp((delta.length() - kDeadZone) / (kThrow - kDeadZone), 0.f, 1.f);
  direction_ = delta.getNormalized() * speed;
  stick_->setPosition(kStickCenter + direction_ * kThrow);
  if (speed == 0 && last_sent_direction_ != Vec2::ZERO) {
    SendMovement(Vec2::ZERO, true);
  }
}

void KitchenScene::CancelRoute() {
  if (target_id_ < 0) {
    return;
  }
  target_id_ = -1;
  route_.clear();
  board_.ShowRoute({}, route_);
  direction_ = Vec2::ZERO;
  SendMovement(direction_, true);
}

void KitchenScene::ChooseStation(int station_id) {
  const auto& player =
      snapshot_->players.at(static_cast<std::size_t>(player_id_));
  const auto* nearest = NearestStation(player, snapshot_->stations);
  CancelRoute();
  if (nearest && nearest->id == station_id) {
    Send("interact");
    return;
  }
  // 自动走近只产生普通方向命令。到达后等待再次点击，避免路过回收桶时丢菜。
  const auto points = RouteToStation(*rendered_level_, player, station_id);
  if (points.empty()) {
    Notify("当前位置无法规划路线，请用摇杆挪一步");
    return;
  }
  route_.assign(points.begin(), points.end());
  target_id_ = station_id;
  route_timeout_ = 14.f;
  board_.ShowRoute(player.position, route_);
}

void KitchenScene::FollowRoute(float seconds) {
  if (route_.empty() || !CanPlay()) {
    return;
  }
  const auto& player =
      snapshot_->players.at(static_cast<std::size_t>(player_id_));
  const auto* nearest = NearestStation(player, snapshot_->stations);
  route_timeout_ -= seconds;
  if ((nearest && nearest->id == target_id_) || route_timeout_ <= 0) {
    if (route_timeout_ <= 0) {
      Notify("路线已停止，请重新点选工位");
    }
    CancelRoute();
    return;
  }
  // 接近拐点减速，给固定步长和局域网快照间隔留出余量。实际位置始终来自房主。
  const Vec2 pos(player.position.x, player.position.y);
  while (!route_.empty()) {
    const auto& next = route_.front();
    const Vec2 delta = Vec2(next.x, next.y) - pos;
    if (delta.length() > 3.f) {
      const float braking = mode_ == PlayMode::Guest ? 40.f : 14.f;
      direction_ =
          delta.getNormalized() * std::min(1.f, delta.length() / braking);
      board_.ShowRoute(player.position, route_);
      return;
    }
    route_.pop_front();
  }
  CancelRoute();
}

void KitchenScene::ResetInput() {
  CancelRoute();
  finger_ = -1;
  keys_.clear();
  direction_ = last_sent_direction_ = Vec2::ZERO;
  last_sent_sprint_ = false;
  stick_->setPosition(kStickCenter);
  pause_button_->CancelPress();
  action_button_->CancelPress();
}

void KitchenScene::RefreshView() {
  if (!snapshot_) {
    return;
  }
  const GameSnapshot& state = *snapshot_;
  last_rendered_revision_ = state.revision;
  if (!rendered_level_ || rendered_level_->id != state.level_id ||
      rendered_level_->order_sequence != state.menu) {
    rendered_level_ = BuildLevel(state.level_id, state.menu);
    BuildMissionCard(*rendered_level_);
  }
  mission_card_->setVisible(std::find(rendered_level_->order_sequence.begin(),
                                      rendered_level_->order_sequence.end(),
                                      rendered_level_->mission_recipe) !=
                            rendered_level_->order_sequence.end());
  RefreshMission(state);
  revenue_label_->setString("¥" + std::to_string(state.revenue) + " / ¥" +
                            std::to_string(state.target_revenue));
  FitText(revenue_label_, 118);
  revenue_label_->setTextColor(
      Color4B(state.won ? Color(115, 241, 183) : theme::kGold));
  time_label_->setString(FormatTime(state.remaining_seconds));
  time_label_->setTextColor(Color4B(
      state.remaining_seconds < 30 ? Color(255, 142, 120) : Color::WHITE));
  role_label_->setString(mode_ == PlayMode::Solo ? "单人主厨"
                         : player_id_ == 0       ? "P1  房主"
                                                 : "P2  伙伴");
  const Station* nearest = nullptr;
  for (const Player& player : state.players) {
    if (player.id != player_id_) {
      continue;
    }
    if (CanPlay()) {
      nearest = NearestStation(player, state.stations);
    }
    // 经过其他工位时不让错误的亮框抢走注意力。
    if (nearest && target_id_ >= 0 && nearest->id != target_id_) {
      nearest = nullptr;
    }
    held_label_->setString(
        DescribeItem(player.held_item ? &*player.held_item : nullptr));
    FitText(held_label_, 133);
    stamina_->clear();
    RoundRect(stamina_, 989, 19, 111.f * player.stamina / kStaminaSeconds, 11,
              5, Color4F(player.exhausted ? theme::kOrange : theme::kGold));
    if (route_.empty()) {
      if (nearest && nearest->type == StationType::Trash && player.held_item) {
        hint_label_->setString("丢弃会清空手中物品，想保留请放在任意平台");
      } else if (nearest && nearest->type == StationType::Customer) {
        hint_label_->setString(
            player.held_item ? "先放下物品，再空手接单"
            : state.orders.size() >= std::size_t(rendered_level_->max_orders)
                ? "订单栏已满，请先出餐"
                : "按 E / 空格接过顾客餐票，倒计时从接单开始");
      } else if (nearest && IsPlatform(nearest->type)) {
        hint_label_->setString("备料台和加号台都能暂存、交换和装盘");
      } else {
        hint_label_->setString(NextStep(player, state));
      }
    } else {
      for (const auto& s : state.stations) {
        if (s.id != target_id_) {
          continue;
        }
        hint_label_->setString("前往" + StationName(s.type) +
                               "中，摇杆或方向键可接管");
        break;
      }
    }
    FitText(hint_label_, 490);
    const bool full =
        nearest && nearest->type == StationType::Customer &&
        state.orders.size() >= std::size_t(rendered_level_->max_orders);
    action_button_->SetText(!route_.empty() ? "停止行走"
                            : full
                                ? "单已满"
                                : ActionCaption(nearest, player, state.menu));
    action_button_->SetFill(
        !nearest || full || nearest->IsProcessing() ? theme::kSlate
        : nearest->type == StationType::Trash       ? theme::kRed
                                                    : theme::kOrange);
    break;
  }
  board_.Render(state, player_id_, nearest);
  if (notice_timer_ <= 0 && !state.event_log.empty()) {
    event_label_->setString(state.event_log.back());
    FitText(event_label_, 490);
  }
  RefreshPhaseOverlay();
  RefreshNetworkStatus();
}

// 断线时收不到新快照，因此连接状态与倒计时不能只在 revision 改变时刷新。
void KitchenScene::RefreshNetworkStatus() {
  pause_button_->setVisible(CanPlay());
  action_button_->setVisible(CanPlay());
  const bool offline = mode_ == PlayMode::Guest && !connected_;
  connection_->setVisible(offline);
  if (offline) {
    const std::string title = connecting_          ? "正在连接 " + host_address_
                              : reconnect_expired_ ? "重连倒计时结束"
                              : snapshot_          ? "与房主断开连接"
                                                   : "无法加入双人厨房";
    connection_title_->setString(title);
    FitText(connection_title_, 646);
    std::string message = connecting_ ? "等待房主确认席位…" : error_;
    if (reconnect_seconds_ > 0.f) {
      message += "\n预计可重连时间  " + FormatTime(reconnect_seconds_) +
                 "  ·  以房主为准";
    } else if (reconnect_expired_) {
      message += "\n请让房主重开，返回菜单重新加入";
    }
    connection_detail_->setString(message);
    FitText(connection_detail_, 654);
    reconnect_button_->setVisible(!connecting_ && !reconnect_expired_);
    reconnect_button_->SetText(token_.empty() ? "重试" : "重连");
    return;
  }
  if (!snapshot_) {
    return;
  }
  const bool spring = snapshot_->level_id == LevelId::SunnyKitchen;
  std::string status = spring ? "四平路校区\n学苑食堂" : "嘉定校区\n秋谷苑";
  if (mode_ == PlayMode::Guest) {
    status += latency_ms_ < 0 ? "\n已连接"
                              : "\n" + std::to_string(latency_ms_) + " ms";
  } else if (mode_ == PlayMode::Host) {
    status += snapshot_->players.size() == 2 && snapshot_->players[1].connected
                  ? "\n搭档在线"
                  : "\n搭档离线";
  }
  network_label_->setString(status);
  FitText(network_label_, 123);
}

void KitchenScene::RefreshPhaseOverlay() {
  const Phase phase = snapshot_->phase;
  const bool guest = mode_ == PlayMode::Guest;
  if (rendered_phase_ != phase) {
    ResetInput();
    if (modal_) {
      modal_->removeFromParent();
    }
    modal_ = nullptr;
    lobby_ready_ = nullptr;
    modal_detail_ = nullptr;
    rendered_phase_ = phase;
    notice_->setVisible(false);
    notice_timer_ = 0;
    if (phase == Phase::Playing) {
      return;
    }
    modal_ = Node::create();
    addChild(modal_, 20);
    AddModalShield(modal_);
    Ticket(modal_, 266, 137, 748, 446);
    const bool spring = snapshot_->level_id == LevelId::SunnyKitchen;
    Icon(modal_, spring ? Art::Blossom : Art::Ginkgo, 348, 521, 57);
    Icon(modal_, spring ? Art::Blossom : Art::Ginkgo, 932, 521, 57);
    const auto back = [this] { ReturnToMenu(); };
    if (phase == Phase::Lobby) {
      Text(modal_, rendered_level_->name + "  ·  双人备餐", 640, 523, 35,
           theme::kBlue);
      modal_detail_ = Text(modal_, "", 640, 417, 23);
      lobby_ready_ = Button::Create(
          "准备", {guest ? 512.f : 365.f, 276}, {256, 64},
          [this] {
            for (const Player& p : snapshot_->players) {
              if (p.id == player_id_) {
                Send("ready", !p.ready);
                break;
              }
            }
          },
          theme::kLake);
      modal_->addChild(lobby_ready_);
      if (!guest) {
        modal_->addChild(Button::Create(
            "开始营业", {659, 276}, {256, 64}, [this] { Send("start"); },
            theme::kOrange));
      }
      modal_->addChild(Button::Create("返回菜单", {521, 174}, {238, 57}, back,
                                      theme::kSlate));
#if (CC_TARGET_PLATFORM == CC_PLATFORM_WIN32)
      if (!guest) {
        // 入站规则需要管理员权限，游戏只负责拉起系统 UAC 提示，不静默改防火墙。
        modal_->addChild(Button::Create(
            "放行防火墙", {760, 174}, {188, 57},
            [this] {
              if (AllowLanFirewall()) {
                Notify("已放行 TCP 47077，请让伙伴重试加入");
              } else {
                Notify("未能确认放行，请检查授权或运行包内的局域网脚本");
              }
            },
            theme::kLake));
      }
#endif
    } else if (phase == Phase::Paused) {
      Text(modal_, "营业暂停", 640, 518, 40, theme::kBlue);
      Text(modal_, "关卡、订单和加工计时均已暂停", 640, 435, 25);
      Text(modal_,
           guest ? "由房主决定是否重新开始" : "继续营业可以接着完成手上的订单",
           640, 390, 21, theme::kSlate);
      modal_->addChild(Button::Create(
          "继续营业", {guest ? 512.f : 365.f, 278}, {256, 68},
          [this] { Send("pause", false); }, theme::kLake));
      if (!guest) {
        modal_->addChild(Button::Create(
            "重新开始", {659, 278}, {256, 68}, [this] { Restart(); },
            theme::kOrange));
      }
      modal_->addChild(Button::Create("返回菜单", {521, 174}, {238, 57}, back,
                                      theme::kSlate));
      modal_->addChild(Button::Create(
          "查菜谱", {315, 175}, {188, 55}, [this] { ShowRecipeBook(modal_); },
          theme::kBlue));
      AddMusicSwitch(modal_, {777, 175}, {188, 55});
    } else {
      Text(modal_, snapshot_->won ? "今日目标达成！" : "收餐了，再接再厉", 640,
           520, 39, snapshot_->won ? theme::kLake : theme::kOrange);
      FitText(Text(modal_,
                   "营业额 " + std::to_string(snapshot_->revenue) +
                       " 元   /   目标 " +
                       std::to_string(snapshot_->target_revenue) + " 元",
                   640, 448, 35),
              610);
      // 营业额已含补贴，结算只说明来源。
      const bool completed = snapshot_->mission_completed;
      const bool offered =
          std::find(snapshot_->menu.begin(), snapshot_->menu.end(),
                    rendered_level_->mission_recipe) != snapshot_->menu.end();
      const std::string result =
          !offered ? "本局未开启"
          : completed
              ? "任务完成，已含补贴 +" + std::to_string(kMissionBonus) + " 元"
              : "任务未完成";
      FitText(Text(modal_, rendered_level_->mission_name + "  ·  " + result,
                   640, 390, 24, completed ? theme::kLake : theme::kSlate),
              640);
      Text(modal_,
           guest ? "等待房主再开一局，或返回菜单"
                 : "营业结束，可再来一局或更换校区",
           640, 339, 21, theme::kSlate);
      // 最高营业额按校区保存；只在本局结算时比较一次，不参与联机判定。
      const std::string best_key =
          "best_revenue_" +
          std::to_string(static_cast<int>(snapshot_->level_id));
      auto* prefs = UserDefault::getInstance();
      const int previous_best = prefs->getIntegerForKey(best_key.c_str(), 0);
      const bool new_best = snapshot_->revenue > previous_best;
      const int best = new_best ? snapshot_->revenue : previous_best;
      if (new_best) {
        prefs->setIntegerForKey(best_key.c_str(), best);
        prefs->flush();
      }
      FitText(
          Text(modal_,
               new_best ? "新纪录！最高营业额 " + std::to_string(best) + " 元"
                        : "最高营业额 " + std::to_string(best) + " 元",
               640, 307, 21, new_best ? theme::kOrange : theme::kSlate),
          610);
      if (!guest) {
        modal_->addChild(Button::Create(
            "再来一局", {365, 219}, {256, 68}, [this] { Restart(); },
            theme::kLake));
      }
      modal_->addChild(Button::Create("返回菜单", {guest ? 512.f : 659.f, 219},
                                      {256, 68}, back));
    }
  }
  // 初次创建大厅时也要显示地址，不能等待下一条准备消息才更新。
  if (phase == Phase::Lobby) {
    std::string detail;
    const auto& level = *rendered_level_;
    detail += "今日菜单：";
    for (std::size_t i = 0; i < level.order_sequence.size(); ++i) {
      if (i) {
        detail += "、";
      }
      detail += RecipeBook::Get(level.order_sequence[i]).name;
    }
    detail += "\n";
    for (const Player& p : snapshot_->players) {
      detail += p.name + (p.id == player_id_ ? "（你）" : "") +
                (!p.connected ? "   等待加入\n"
                 : p.ready    ? "   已准备\n"
                              : "   未准备\n");
      if (p.id == player_id_) {
        lobby_ready_->SetText(p.ready ? "取消准备" : "准备");
      }
    }
    if (!error_.empty()) {
      detail += error_;
    } else if (guest) {
      detail += "已加入 " + host_address_ + "，双方准备后房主开局";
    } else {
      detail += "伙伴输入 " + local_ip_ + " 加入   ·   端口 47077";
    }
    modal_detail_->setString(detail);
    FitText(modal_detail_, 689);
  }
}

void KitchenScene::Restart() {
  // 重置统一回到 Lobby。单人席位默认已准备，直接开局；联机留在大厅等待双方。
  if (Send("restart").accepted && mode_ == PlayMode::Solo) {
    Send("start");
  }
}

ActionResult KitchenScene::Send(const std::string& action, bool flag, float x,
                                float y) {
  if (action == "interact" && !route_.empty()) {
    CancelRoute();
    return ActionResult::Ok();
  }
  Command command{action, sequence_++, x, y, flag};
  if (mode_ == PlayMode::Guest) {
    if (!connected_) {
      return ActionResult::Reject(RejectCode::InvalidPlayer, "尚未连接");
    }
    transport_.SendCommand(command);
    return ActionResult::Ok();  // 已入队，最终结果由房主的 ack 和快照决定。
  }
  if (!room_) {
    return ActionResult::Reject(RejectCode::WrongPhase, "房间正在初始化");
  }
  const auto before = snapshot_;
  const ActionResult result = room_->Apply(player_id_, command);
  if (action != "move") {
    snapshot_ = room_->Snapshot();
    RefreshView();
    GameAudio::PlaySnapshotDelta(before ? &*before : nullptr, *snapshot_);
    if (!result.accepted) {
      GameAudio::PlayError();
    }
    if (!result.accepted || action == "interact") {
      Notify(result.message);
    }
  }
  return result;
}

void KitchenScene::SendMovement(const Vec2& direction, bool force) {
  if (!CanPlay()) {
    return;
  }
  const bool sprint =
      direction != Vec2::ZERO &&
      (keys_.count(Key::KEY_SHIFT) || keys_.count(Key::KEY_RIGHT_SHIFT));
  // 沿直线寻路时方向可能不变，仍须立即发送 Shift 按下和松开。
  if (!force && sprint == last_sent_sprint_ &&
      ((mode_ == PlayMode::Guest && resend_timer_ > 0) ||
       (direction - last_sent_direction_).lengthSquared() < 0.0025F)) {
    return;
  }
  resend_timer_ = 0.04F;
  last_sent_direction_ = direction;
  last_sent_sprint_ = sprint;
  Send("move", sprint, direction.x, direction.y);
}

void KitchenScene::Notify(const std::string& text) {
  if (text.empty() || text == "操作成功") {
    return;
  }
  notice_timer_ = 2.f;
  const bool overlay = modal_ != nullptr;
  notice_->setVisible(overlay);
  Label* label = overlay ? notice_ : event_label_;
  label->setString(text);
  FitText(label, overlay ? 854.0F : 490.0F);
}

void KitchenScene::OnServerMessage(const Json& value) {
  try {
    const std::string type = value.at("type").get<std::string>();
    if (type == "join_error") {
      connecting_ = connected_ = false;
      error_ = value.value("message", "无法加入房间");
      GameAudio::PlayError();
    } else if (type == "join_ok") {
      GameSnapshot incoming =
          SnapshotFromJson(value.at("state").at("snapshot"));
      const int seat = value.at("player_id").get<int>();
      const std::string token = value.at("token").get<std::string>();
      if (seat != 1 || incoming.players.size() != 2 || token.empty()) {
        throw std::invalid_argument("Invalid guest seat");
      }
      // 断线前的命令可能已执行，但回执尚未到达。重连后从双方都没用过的序号继续。
      sequence_ =
          std::max(sequence_, value.value("last_sequence", uint64_t{0}) + 1);
      player_id_ = seat;
      token_ = token;
      const auto before = snapshot_;
      snapshot_ = std::move(incoming);
      GameAudio::PlaySnapshotDelta(before ? &*before : nullptr, *snapshot_);
      connected_ = true;
      connecting_ = false;
      auto* prefs = UserDefault::getInstance();
      prefs->setStringForKey("lan_reconnect_token", token_);
      prefs->setStringForKey("lan_last_host", host_address_);
      prefs->flush();
      reconnect_seconds_ = 0;
      reconnect_expired_ = false;
      last_rendered_revision_ = UINT64_MAX;
    } else if (type == "snapshot" && connected_) {
      GameSnapshot incoming = SnapshotFromJson(value.at("snapshot"));
      if (!snapshot_ || incoming.revision > snapshot_->revision) {
        const auto before = snapshot_;
        snapshot_ = std::move(incoming);
        GameAudio::PlaySnapshotDelta(before ? &*before : nullptr, *snapshot_);
      }
    } else if (type == "ack" && connected_) {
      // 回执只反馈操作结果。物品、订单和营业额统一从房主快照刷新。
      if (!value.value("accepted", false)) {
        Notify(value.value("message", "操作被拒绝"));
        GameAudio::PlayError();
      }
    } else if (type == "pong") {
      const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
      const int64_t sent = value.value("time", now);
      latency_ms_ = static_cast<int>(std::clamp<int64_t>(now - sent, 0, 9999));
    }
  } catch (const std::exception&) {
    transport_.Stop();
    connected_ = connecting_ = false;
    error_ = "收到异常数据，已停止同步，请重连";
    ResetInput();
  }
}

void KitchenScene::OnTransportError(const std::string& error) {
  std::lock_guard<std::mutex> lock(queue_mutex_);
  if (transport_errors_.size() >= 16) {
    transport_errors_.pop_front();
  }
  transport_errors_.push_back(error);
}

void KitchenScene::DrainNetwork(float seconds) {
  std::deque<Json> incoming;
  std::deque<std::string> errors;
  {
    // 仅在交换队列时持锁，解析和创建节点都在锁外的 Cocos 主线程执行。
    std::lock_guard<std::mutex> lock(queue_mutex_);
    incoming.swap(network_messages_);
    errors.swap(transport_errors_);
  }
  for (const auto& value : incoming) {
    OnServerMessage(value);
  }
  for (const auto& error : errors) {
    if (mode_ != PlayMode::Guest) {
      Notify(error);
      GameAudio::PlayError();
      continue;
    }
    if (connected_ && snapshot_ &&
        (snapshot_->phase == Phase::Playing ||
         snapshot_->phase == Phase::Paused)) {
      reconnect_seconds_ = kReconnectRetentionSeconds;
      reconnect_expired_ = false;
    }
    connected_ = connecting_ = false;
    ResetInput();
    error_ = error;
    GameAudio::PlayError();
  }
  if (mode_ == PlayMode::Guest && !connected_ && reconnect_seconds_ > 0.f) {
    reconnect_seconds_ = std::max(0.f, reconnect_seconds_ - seconds);
    reconnect_expired_ = reconnect_seconds_ == 0.f;
  }
}

void KitchenScene::update(float delta_seconds) {
  resend_timer_ = std::max(0.f, resend_timer_ - delta_seconds);
  if (notice_timer_ > 0) {
    notice_timer_ -= delta_seconds;
    if (notice_timer_ <= 0) {
      notice_->setVisible(false);
    }
  }
  // 先接收房主的最新位置，再跟随路径。只有单人和房主持有房间并推进模拟。
  if (mode_ != PlayMode::Solo) {
    DrainNetwork(delta_seconds);
  }
  FollowRoute(delta_seconds);
  SendMovement(direction_);
  if (room_) {
    room_->Tick(delta_seconds);
    if (!snapshot_ || room_->Revision() != snapshot_->revision) {
      const auto before = snapshot_;
      snapshot_ = room_->Snapshot();
      GameAudio::PlaySnapshotDelta(before ? &*before : nullptr, *snapshot_);
    }
  }
  // 本机每个新版本都能看到走位。网络广播独立限频，不必重建每帧不变的图标。
  if (snapshot_ && snapshot_->revision != last_rendered_revision_) {
    RefreshView();
  }
  refresh_timer_ += delta_seconds;
  if (refresh_timer_ >= 0.075F) {
    if (mode_ == PlayMode::Host) {
      transport_.BroadcastSnapshots();
    }
    RefreshNetworkStatus();
    refresh_timer_ = 0;
  }
}

void KitchenScene::PauseFromLifecycle() {
  SendMovement(Vec2::ZERO, true);
  ResetInput();
  GameAudio::StopLoops();
  if (mode_ != PlayMode::Guest && CanPlay()) {
    Send("pause", true);
    if (mode_ == PlayMode::Host) {
      transport_.BroadcastSnapshots();
    }
  }
}

void KitchenScene::ReturnToMenu() {
  GameAudio::StopLoops();
  transport_.Stop();
  Director::getInstance()->replaceScene(MainScene::Create());
}

void KitchenScene::onExit() {
  unscheduleUpdate();
  // 回调捕获了 this。先等待工作线程退出，再释放房间，最后交给基类清理场景。
  GameAudio::StopLoops();
  transport_.Stop();
  room_.reset();
  Scene::onExit();
}

}  // namespace kitchen::ui
