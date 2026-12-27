#include "KitchenScene.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "core/Recipe.h"
#include "ui/GameAudio.h"
#include "ui/MainScene.h"

USING_NS_CC;

namespace kitchen::ui {
namespace {

const Vec2 kStickCenter(92, 96);
constexpr float kThrow = 54.f;
constexpr float kDeadZone = 8.f;

std::string FormatTime(float seconds) {
    const int whole = std::max(0, static_cast<int>(std::ceil(seconds)));
    return std::to_string(whole / 60) + ":" + (whole % 60 < 10 ? "0" : "") +
           std::to_string(whole % 60);
}

// 文案只解释操作意图。是否允许执行、能否得分仍由 GameSession 校验。
std::string ActionCaption(const Station* station, const Player& player) {
    if (!station) return "交互";
    const Item* hand = player.held_item ? &*player.held_item : nullptr;
    const auto source = [hand](Ingredient i) -> std::string {
        if (!hand) return "取" + IngredientName(i);
        if (hand->kind == ItemKind::Food && hand->ingredient == i &&
            !hand->chopped && hand->heat == HeatState::Raw) return "放回原箱";
        return "手中有物";
    };
    switch (station->type) {
        case StationType::PorkChopSource: return source(Ingredient::PorkChop);
        case StationType::GreensSource: return source(Ingredient::Greens);
        case StationType::DoughSource: return source(Ingredient::Dough);
        case StationType::PlateSource:
            if (!hand) return "取餐盘";
            return hand->kind == ItemKind::Plate && hand->foods.empty() ? "归还空盘" : "手中有物";
        case StationType::Staging:
            if (hand) return station->item ? "交换" : "暂存";
            return station->item ? "取回" : "空台";
        case StationType::Trash: return "丢弃";
        case StationType::Serving: return "出餐";
        case StationType::Assembly:
            if (!station->item) return "放下";
            return player.held_item ? "合并装盘" : "拿起";
        case StationType::CuttingBoard:
        case StationType::Stove:
            if (station->type == StationType::Stove && station->item &&
                station->item->heat == HeatState::Cooked && hand && hand->kind == ItemKind::Plate)
                return "直接装盘";
            if (station->item && hand) return "已占用";
            if (station->IsProcessing()) return "加工中";
            if (station->item) return station->item->IsBurnt() ? "取走焦菜" : "取出";
            return station->type == StationType::Stove ? "加热" : "切配";
    }
    return "交互";
}

bool HasOrder(const GameSnapshot& state, RecipeId id) {
    return std::any_of(state.orders.begin(), state.orders.end(), [id](const Order& order) {
        return order.recipe == id && order.remaining_seconds > 0;
    });
}

// 只针对现有两种双食材配方求缺项。手持餐盘和台面暂存统一使用这个判断。
std::optional<Ingredient> MissingIngredient(const Item& plate, const Recipe& recipe) {
    if (plate.foods.size() != 1 || recipe.required_foods.size() != 2) return std::nullopt;
    const Ingredient have = plate.foods.front().ingredient;
    const Ingredient first = recipe.required_foods[0].ingredient;
    const Ingredient second = recipe.required_foods[1].ingredient;
    if (have == first) return second;
    if (have == second) return first;
    return std::nullopt;
}

// 一盘大排或面条既能独立交付，也能补青菜做另一道菜。只提示当前有订单的选择，
// 最终是否匹配仍由规则层判断。未交付的餐盘可以先寄存在装盘台上。
std::string PlateHint(const Item& plate, const GameSnapshot& state) {
    if (plate.foods.empty()) return "端盘去炉灶接熟食，或去装盘台合并";
    std::string ready;
    std::string additions;
    for (const Recipe& recipe : RecipeBook::All()) {
        if (!HasOrder(state, recipe.id)) continue;
        if (RecipeBook::Matches(plate, recipe.id)) {
            ready = recipe.name + "可出餐";
            continue;
        }
        const auto missing = MissingIngredient(plate, recipe);
        if (!missing) continue;
        const std::string food = *missing == Ingredient::Dough ? "熟面条" : "熟" + IngredientName(*missing);
        if (!additions.empty()) additions += "，或";
        additions += "加" + food + "做" + recipe.name;
    }
    if (!ready.empty()) return additions.empty() ? ready : ready + "，也可" + additions;
    if (!additions.empty()) return "放回装盘台，" + additions;
    return "当前订单不需要这份搭配，可暂存到装盘台或回收";
}

std::string NextStep(const Player& player, const GameSnapshot& state) {
    const auto& stations = state.stations;
    const Item* item = player.held_item ? &*player.held_item : nullptr;
    if (!item) {
        for (const auto& s : stations) {
            if (s.type == StationType::Stove && s.item && !s.IsProcessing())
                return s.item->IsBurnt() ? "取出焦菜，送到回收桶" : "食材已熟！立即从炉灶取出";
        }
        for (const auto& s : stations) {
            if (!s.item) continue;
            if (s.IsProcessing()) return StationName(s.type) + "正在加工，完成后再取出";
            if (s.type == StationType::CuttingBoard) return "切配完成，拿起食材送到炉灶";
            if (s.type == StationType::Assembly && s.item->kind == ItemKind::Food &&
                s.item->heat == HeatState::Cooked) return "去餐盘架取空盘，回原装盘台合并";
        }
        // 放回盘子是做双拼的中间步骤。已有单份熟食时提示缺哪种原料。
        for (const auto& s : stations) {
            if (s.type != StationType::Assembly || !s.item || s.item->kind != ItemKind::Plate) continue;
            if (s.item->foods.empty()) return "餐盘已放好，去取食材切配、加热";
            for (const auto& recipe : RecipeBook::All()) {
                if (!HasOrder(state, recipe.id)) continue;
                if (const auto missing = MissingIngredient(*s.item, recipe)) {
                    return "要做" + recipe.name + "，取" + IngredientName(*missing) +
                           "切配、加热，回原台合并";
                }
            }
        }
        return "WASD 移动 · E / 空格取放 · 点击工位走近，再点取放";
    }
    if (item->IsBurnt()) return "去回收桶清理焦菜";
    if (item->kind == ItemKind::Plate) return PlateHint(*item, state);
    if (!item->chopped) {
        if (std::none_of(stations.begin(), stations.end(), [](const Station& s) {
                return s.type == StationType::CuttingBoard && !s.item;
            })) return "切配台已占用，可暂存在备料台或放回原箱";
        return item->ingredient == Ingredient::Dough ? "把面坯送到切配台切面，切好再取" :
            "把" + IngredientName(item->ingredient) + "送到切配台，切好再取";
    }
    if (item->heat == HeatState::Raw) return "去炉灶加热，熟后 4 秒内取出";
    for (const auto& s : stations) {
        if (s.type == StationType::Assembly && s.item && s.item->kind == ItemKind::Plate)
            return "去放有餐盘的装盘台，合并这份熟食";
    }
    return "去装盘台放下熟食，配上餐盘";
}

}  // namespace

Scene* KitchenScene::Create(LevelId level, bool coop, const std::string& host, bool reconnect) {
    auto* scene = new (std::nothrow) KitchenScene();
    if (!scene) return nullptr;
    // 每次创建独立的场景配置，避免同时切换场景时写同一个全局请求。
    scene->requested_level_ = level;
    scene->mode_ = !coop ? PlayMode::Solo : host.empty() ? PlayMode::Host : PlayMode::Guest;
    scene->host_address_ = host;
    if (reconnect) scene->token_ = UserDefault::getInstance()->getStringForKey("lan_reconnect_token");
    if (scene->init()) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool KitchenScene::init() {
    if (!Scene::init()) return false;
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
    room_ = std::make_unique<RoomController>(requested_level_, mode_ == PlayMode::Host);
    if (mode_ == PlayMode::Solo) {
        Send("start");
        return;
    }
    ShowLocalIpv4([this](const std::string& ip) { local_ip_ = ip; });
    // 房主端由传输层分发消息，授权和同步集中在 RoomController，不从线程触碰节点。
    const bool started = transport_.StartHost(
        kDefaultPort,
        [this](const std::string& name, const std::string& token) { return room_->Join(name, token); },
        [this](int id, const Command& command) {
            const ActionResult result = room_->Apply(id, command);
            return Json{{"protocol", kProtocolVersion}, {"type", "ack"},
                        {"sequence", command.sequence}, {"accepted", result.accepted},
                        {"code", static_cast<int>(result.code)}, {"message", result.message}};
        },
        [this](int id) { room_->MarkConnected(id, false); },
        [this] { return room_->SnapshotMessage(); },
        [this](const std::string& error) { OnTransportError(error); });
    if (!started) error_ = "建房失败，请检查端口 47077 后返回菜单重试";
    snapshot_ = room_->Snapshot();
    RefreshView();
}

void KitchenScene::ConnectGuest() {
    if (connecting_) return;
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
    transport_.StartClient(host_address_, kDefaultPort, token_, "伙伴",
        [this](const Json& value) {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            if (network_messages_.size() >= 64) network_messages_.pop_front();
            network_messages_.push_back(value);
        },
        [this](const std::string& error) { OnTransportError(error); });
}

void KitchenScene::BuildInterface() {
    scenery_ = Node::create();
    addChild(scenery_, -4);
    auto* tint = LayerColor::create(Color4B(9, 36, 61, 150), 1280, 720);
    addChild(tint, -3);
    Panel(this, 0, 606, 1280, 114, theme::Ink, 0);
    score_label_ = Text(this, "0 / 0", 84, 685, 27, theme::Gold);
    time_label_ = Text(this, "--:--", 84, 638, 36, Color::WHITE);
    board_.Attach(this);
    pause_button_ = Button::Create("暂停", {1127, 637}, {136, 62}, [this] { Send("pause", true); }, theme::Blue);
    addChild(pause_button_, 6);

    // 伙伴在首个快照到达前还不知道房主选择了哪张地图，先预留任务卡位置。
    mission_card_ = Node::create();
    mission_card_->setPosition({14, 230});
    addChild(mission_card_, 2);
    Panel(this, 1125, 253, 141, 329, theme::Paper, 20);
    role_label_ = Text(this, "", 1195, 551, 20, theme::Blue);
    auto* portrait = Sprite::create("chefs.png", cocos2d::Rect(0, mode_ == PlayMode::Guest ? 512.f : 0.f, 256, 256));
    SmoothIcon(portrait);
    portrait->setScale(78.f / 256);
    portrait->setPosition(1195, 496);
    addChild(portrait, 3);
    Text(this, "手中物品", 1195, 443, 17, theme::Slate);
    held_label_ = Text(this, "", 1195, 407, 21);
    Panel(this, 1139, 378, 113, 2, theme::Mist, 0);
    network_label_ = Text(this, "", 1195, 314, 18, theme::Lake);
    Panel(this, 1125, 164, 141, 76, theme::Ink, 16);
    Text(this, "Shift  冲刺", 1195, 214, 18, theme::Paper);
    Panel(this, 1140, 183, 111, 11, theme::Slate, 5);
    stamina_ = DrawNode::create();
    addChild(stamina_, 2);
    Panel(this, 191, 11, 896, 83, theme::Ink, 20);
    hint_label_ = Text(this, "", 640, 69, 24, theme::Gold);
    event_label_ = Text(this, "", 640, 34, 20, theme::Mist);

    action_button_ = Button::Create("交互", {1111, 36}, {160, 106},
        [this] { if (CanPlay()) Send("interact"); }, theme::Orange);
    addChild(action_button_, 6);
    // 单独的连接遮罩可以覆盖大厅、暂停与结算，也支持首次连接失败后立即返回。
    connection_ = Node::create();
    addChild(connection_, 30);
    connection_->setVisible(false);
    AddModalShield(connection_);
    Ticket(connection_, 276, 175, 728, 370);
    connection_title_ = Text(connection_, "", 640, 475, 35, theme::Blue);
    connection_detail_ = Text(connection_, "", 640, 374, 23);
    reconnect_button_ = Button::Create("重试", {369, 230}, {254, 65}, [this] { ConnectGuest(); }, theme::Lake);
    connection_->addChild(reconnect_button_);
    connection_->addChild(Button::Create("返回菜单", {657, 230}, {254, 65},
        [this] { ReturnToMenu(); }, theme::Slate));
    notice_ = Text(this, "", 640, 94, 22, theme::Gold);
    notice_->setLocalZOrder(35);
    notice_->setVisible(false);
}

void KitchenScene::BuildMissionCard(const KitchenLevel& level) {
    // 图标、菜名与食材直接读取关卡和菜谱，避免将具体任务写死在界面里。
    mission_card_->removeAllChildren();
    const auto& recipe = RecipeBook::Get(level.mission_recipe);
    constexpr float center = 70.5F;
    Panel(mission_card_, 0, 0, 141, 352, theme::Paper, 20);
    Icon(mission_card_, Art::Bicycle, 28, 322, 31);
    FitText(Text(mission_card_, "校园任务", 87, 322, 19, theme::Blue), 83);
    Panel(mission_card_, 14, 297, 113, 2, theme::Mist, 0);
    FitText(Text(mission_card_, level.mission_name, center, 274, 22, theme::Ink), 121);
    Icon(mission_card_, RecipeIcon(level.mission_recipe), center, 212, 86);
    FitText(Text(mission_card_, recipe.name, center, 151, 22, theme::Blue), 121);
    std::string ingredients;
    for (const Item& food : recipe.required_foods) {
        if (!ingredients.empty()) ingredients += " + ";
        ingredients += IngredientName(food.ingredient);
    }
    FitText(Text(mission_card_, ingredients, center, 118, 18, theme::Slate), 121);
    FitText(Text(mission_card_, "首次 +" + std::to_string(kMissionBonus) + " 分",
                 center, 81, 20, theme::Orange), 121);

    mission_stamp_node_ = Node::create();
    mission_stamp_node_->setPosition({center, 36});
    mission_stamp_node_->setRotation(-6.f);
    mission_card_->addChild(mission_stamp_node_, 1);
    mission_stamp_ = DrawNode::create();
    mission_stamp_node_->addChild(mission_stamp_);
    mission_status_ = Text(mission_stamp_node_, "", 0, 0, 19, theme::Slate);
}

void KitchenScene::RefreshMission(const GameSnapshot& state) {
    // 任务菜可能因超时暂时消失，等它补单后仍可领奖。重连、重开沿用同一条刷新路径。
    const bool active = state.phase != Phase::Finished && HasOrder(state, rendered_level_->mission_recipe);
    const char* status = state.mission_completed ? "任务完成" :
                         state.phase == Phase::Finished ? "未完成" :
                         active ? "待交付" : "等候来单";
    if (mission_status_->getString() == status) return;
    const bool just_completed = state.mission_completed && mission_status_->getString() != status;
    const Color color = state.mission_completed ? theme::Red : active ? theme::Blue : theme::Slate;
    mission_stamp_->clear();
    // 外圈朱红、内圈纸色，像盖在任务卡上的印章，而不是普通状态胶囊。
    RoundRect(mission_stamp_, -57.5F, -21.0F, 115, 42, 20, Color4F(color));
    RoundRect(mission_stamp_, -54.5F, -18.0F, 109, 36, 17, Color4F(theme::Paper));
    mission_status_->setString(status);
    mission_status_->setTextColor(Color4B(color));
    FitText(mission_status_, 101);
    mission_stamp_node_->stopAllActions();
    mission_stamp_node_->setScale(1.0F);
    mission_stamp_node_->setRotation(state.mission_completed ? -8.f : -6.f);
    if (just_completed) {
        mission_stamp_node_->runAction(Sequence::create(
            ScaleTo::create(0.10F, 1.18F), ScaleTo::create(0.10F, 0.96F),
            ScaleTo::create(0.06F, 1.0F), nullptr));
    }
}

bool KitchenScene::CanPlay() const {
    return snapshot_ && rendered_level_ && rendered_level_->id == snapshot_->level_id &&
           snapshot_->phase == Phase::Playing && connected_;
}

void KitchenScene::BindInput() {
    auto* base = DrawNode::create();
    base->drawSolidCircle(kStickCenter, 83, 0, 64, Color4F(0.04F, 0.18F, 0.31F, 0.86F));
    base->drawCircle(kStickCenter, 77, 0, 64, false, Color4F(theme::Mist));
    for (const Vec2 v : {Vec2(1, 0), Vec2(-1, 0), Vec2(0, 1), Vec2(0, -1)})
        base->drawSolidCircle(kStickCenter + v * 65, 4, 0, 12, Color4F(theme::Gold));
    addChild(base, 6);
    stick_ = DrawNode::create();
    stick_->drawSolidCircle({0, -3}, 38, 0, 40, Color4F(theme::Ink));
    stick_->drawSolidCircle(Vec2::ZERO, 38, 0, 40, Color4F(theme::Paper));
    stick_->drawSolidCircle(Vec2::ZERO, 31, 0, 40, Color4F(theme::Blue));
    stick_->setPosition(kStickCenter);
    addChild(stick_, 7);

    // 只认按下摇杆的手指，另一只手可同时点交互。按下立即响应，无需先拖一帧。
    auto* joystick = EventListenerTouchOneByOne::create();
    joystick->setSwallowTouches(true);
    joystick->onTouchBegan = [this](Touch* t, Event*) {
        if (!CanPlay() || finger_ >= 0 || t->getLocation().distance(kStickCenter) > 97) return false;
        CancelRoute();
        finger_ = t->getID();
        SetStick(t->getLocation());
        SendMovement(direction_, true);
        return true;
    };
    joystick->onTouchMoved = [this](Touch* t, Event*) {
        if (finger_ == t->getID()) SetStick(t->getLocation());
    };
    auto stop = [this](Touch* t, Event*) {
        if (finger_ != t->getID()) return;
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
        return CanPlay() && finger_ == -1 && board_.StationAt(t->getLocation(), snapshot_->stations) >= 0;
    };
    tap->onTouchEnded = [this](Touch* t, Event*) {
        if (!CanPlay() || finger_ >= 0 || t->getStartLocation().distance(t->getLocation()) > 25) return;
        const int id = board_.StationAt(t->getLocation(), snapshot_->stations);
        if (id >= 0 && id == board_.StationAt(t->getStartLocation(), snapshot_->stations)) ChooseStation(id);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(tap, this);

    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](Key key, Event*) {
        if (!connected_ || !snapshot_ || !keys_.insert(key).second) return;
        if (key == Key::KEY_P || key == Key::KEY_CAPITAL_P || key == Key::KEY_ESCAPE) {
            if (CanPlay() || snapshot_->phase == Phase::Paused) Send("pause", CanPlay());
        } else if (CanPlay() && (key == Key::KEY_SPACE || key == Key::KEY_E || key == Key::KEY_CAPITAL_E)) {
            Send("interact");
        } else if (CanPlay() && finger_ == -1) {
            ApplyKeys();
        }
    };
    keyboard->onKeyReleased = [this](Key key, Event*) {
        if (keys_.erase(key) && CanPlay() && finger_ == -1) ApplyKeys();
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
}

void KitchenScene::ApplyKeys() {
    const auto down = [this](Key arrow, Key letter, Key capital) {
        return (keys_.count(arrow) || keys_.count(letter) || keys_.count(capital)) ? 1.f : 0.f;
    };
    const float x = down(Key::KEY_RIGHT_ARROW, Key::KEY_D, Key::KEY_CAPITAL_D) -
                    down(Key::KEY_LEFT_ARROW, Key::KEY_A, Key::KEY_CAPITAL_A);
    const float y = down(Key::KEY_UP_ARROW, Key::KEY_W, Key::KEY_CAPITAL_W) -
                    down(Key::KEY_DOWN_ARROW, Key::KEY_S, Key::KEY_CAPITAL_S);
    if (!route_.empty() && x == 0 && y == 0) return;
    CancelRoute();
    direction_ = Vec2(x, y).getNormalized();
    stick_->setPosition(kStickCenter + direction_ * kThrow);
    SendMovement(direction_, true);
}

void KitchenScene::SetStick(const Vec2& location) {
    const Vec2 delta = location - kStickCenter;
    // 中央小范围滤除抖动，死区之外连续变速。松手/回中直接发送停止，不等节流。
    const float speed = std::clamp((delta.length() - kDeadZone) / (kThrow - kDeadZone), 0.f, 1.f);
    direction_ = delta.getNormalized() * speed;
    stick_->setPosition(kStickCenter + direction_ * kThrow);
    if (speed == 0 && last_sent_direction_ != Vec2::ZERO) SendMovement(Vec2::ZERO, true);
}

void KitchenScene::CancelRoute() {
    if (target_id_ < 0) return;
    target_id_ = -1;
    route_.clear();
    board_.ShowRoute({}, route_);
    direction_ = Vec2::ZERO;
    SendMovement(direction_, true);
}

void KitchenScene::ChooseStation(int station_id) {
    const auto& player = snapshot_->players.at(static_cast<size_t>(player_id_));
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
    if (route_.empty() || !CanPlay()) return;
    const auto& player = snapshot_->players.at(static_cast<size_t>(player_id_));
    const auto* nearest = NearestStation(player, snapshot_->stations);
    route_timeout_ -= seconds;
    if ((nearest && nearest->id == target_id_) || route_timeout_ <= 0) {
        if (route_timeout_ <= 0) Notify("路线已停止，请重新点选工位");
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
            direction_ = delta.getNormalized() * std::min(1.f, delta.length() / braking);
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
    stick_->setPosition(kStickCenter);
    pause_button_->CancelPress();
    action_button_->CancelPress();
}

void KitchenScene::RefreshView() {
    if (!snapshot_) return;
    const GameSnapshot& state = *snapshot_;
    last_rendered_revision_ = state.revision;
    if (!rendered_level_ || rendered_level_->id != state.level_id) {
        rendered_level_ = BuildLevel(state.level_id);
        scenery_->removeAllChildren();
        Campus(scenery_, state.level_id);
        BuildMissionCard(*rendered_level_);
    }
    RefreshMission(state);
    score_label_->setString(std::to_string(state.score) + " / " + std::to_string(state.target_score));
    FitText(score_label_, 151);
    score_label_->setTextColor(Color4B(state.won ? Color(115, 241, 183) : theme::Gold));
    time_label_->setString(FormatTime(state.remaining_seconds));
    time_label_->setTextColor(Color4B(state.remaining_seconds < 30 ? Color(255, 142, 120) : Color::WHITE));
    role_label_->setString(mode_ == PlayMode::Solo ? "单人主厨" : player_id_ == 0 ? "P1  房主" : "P2  伙伴");
    const Station* nearest = nullptr;
    for (const Player& player : state.players) {
        if (player.id != player_id_) continue;
        if (CanPlay()) nearest = NearestStation(player, state.stations);
        // 经过其他工位时不让错误的亮框抢走注意力。
        if (nearest && target_id_ >= 0 && nearest->id != target_id_) nearest = nullptr;
        held_label_->setString(DescribeItem(player.held_item ? &*player.held_item : nullptr));
        FitText(held_label_, 133);
        stamina_->clear();
        RoundRect(stamina_, 1140, 183, 111.f * player.stamina / kStaminaSeconds, 11, 5,
                  Color4F(player.exhausted ? theme::Orange : theme::Gold));
        if (route_.empty()) {
            if (nearest && nearest->type == StationType::Trash && player.held_item)
                hint_label_->setString("丢弃会清空手中物品，想保留请放在备料台");
            else if (nearest && nearest->type == StationType::Staging)
                hint_label_->setString("备料台 · 空手取回，持物暂存，双方都有物品时交换");
            else
                hint_label_->setString(NextStep(player, state));
        } else {
            for (const auto& s : state.stations) {
                if (s.id != target_id_) continue;
                hint_label_->setString("前往" + StationName(s.type) + "中，摇杆或方向键可接管");
                break;
            }
        }
        FitText(hint_label_, 858);
        action_button_->SetText(route_.empty() ? ActionCaption(nearest, player) : "停止行走");
        action_button_->SetFill(!nearest || nearest->IsProcessing() ? theme::Slate :
                                nearest->type == StationType::Trash ? theme::Red : theme::Orange);
        break;
    }
    board_.Render(state, player_id_, nearest);
    if (notice_timer_ <= 0 && !state.event_log.empty()) {
        event_label_->setString(state.event_log.back());
        FitText(event_label_, 860);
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
        const std::string title = connecting_ ? "正在连接 " + host_address_ :
            reconnect_expired_ ? "重连倒计时结束" : snapshot_ ? "与房主断开连接" : "无法加入双人厨房";
        connection_title_->setString(title);
        FitText(connection_title_, 646);
        std::string message = connecting_ ? "等待房主确认席位…" : error_;
        if (reconnect_seconds_ > 0.f) {
            message += "\n预计可重连时间  " + FormatTime(reconnect_seconds_) + "  ·  以房主为准";
        } else if (reconnect_expired_) {
            message += "\n请让房主重开，返回菜单重新加入";
        }
        connection_detail_->setString(message);
        FitText(connection_detail_, 654);
        reconnect_button_->setVisible(!connecting_ && !reconnect_expired_);
        reconnect_button_->SetText(token_.empty() ? "重试" : "重连");
        return;
    }
    if (!snapshot_) return;
    const bool spring = snapshot_->level_id == LevelId::SunnyKitchen;
    std::string status = spring ? "四平路校区\n学苑食堂" : "嘉定校区\n秋谷苑";
    if (mode_ == PlayMode::Guest) {
        status += latency_ms_ < 0 ? "\n已连接" : "\n" + std::to_string(latency_ms_) + " ms";
    } else if (mode_ == PlayMode::Host) {
        status += snapshot_->players.size() == 2 && snapshot_->players[1].connected ? "\n搭档在线" : "\n搭档离线";
    }
    network_label_->setString(status);
    FitText(network_label_, 123);
}

void KitchenScene::RefreshPhaseOverlay() {
    const Phase phase = snapshot_->phase;
    const bool guest = mode_ == PlayMode::Guest;
    if (rendered_phase_ != phase) {
        ResetInput();
        if (modal_) modal_->removeFromParent();
        modal_ = nullptr;
        lobby_ready_ = nullptr;
        modal_detail_ = nullptr;
        rendered_phase_ = phase;
        notice_->setVisible(false);
        notice_timer_ = 0;
        if (phase == Phase::Playing) return;
        modal_ = Node::create();
        addChild(modal_, 20);
        AddModalShield(modal_);
        Ticket(modal_, 266, 137, 748, 446);
        const bool spring = snapshot_->level_id == LevelId::SunnyKitchen;
        Icon(modal_, spring ? Art::Blossom : Art::Ginkgo, 348, 521, 57);
        Icon(modal_, spring ? Art::Blossom : Art::Ginkgo, 932, 521, 57);
        const auto back = [this] { ReturnToMenu(); };
        if (phase == Phase::Lobby) {
            Text(modal_, rendered_level_->name + "  ·  双人备餐", 640, 523, 35, theme::Blue);
            modal_detail_ = Text(modal_, "", 640, 417, 23);
            lobby_ready_ = Button::Create("准备", {guest ? 512.f : 365.f, 276}, {256, 64}, [this] {
                for (const Player& p : snapshot_->players) {
                    if (p.id == player_id_) {
                        Send("ready", !p.ready);
                        break;
                    }
                }
            }, theme::Lake);
            modal_->addChild(lobby_ready_);
            if (!guest) modal_->addChild(Button::Create("开始营业", {659, 276}, {256, 64},
                [this] { Send("start"); }, theme::Orange));
            modal_->addChild(Button::Create("返回菜单", {521, 174}, {238, 57}, back, theme::Slate));
        } else if (phase == Phase::Paused) {
            Text(modal_, "营业暂停", 640, 518, 40, theme::Blue);
            Text(modal_, "关卡、订单和加工计时均已暂停", 640, 435, 25);
            Text(modal_, guest ? "由房主决定是否重新开始" : "继续营业可以接着完成手上的订单",
                 640, 390, 21, theme::Slate);
            modal_->addChild(Button::Create("继续营业", {guest ? 512.f : 365.f, 278}, {256, 68},
                [this] { Send("pause", false); }, theme::Lake));
            if (!guest) modal_->addChild(Button::Create("重新开始", {659, 278}, {256, 68},
                [this] { Restart(); }, theme::Orange));
            modal_->addChild(Button::Create("返回菜单", {521, 174}, {238, 57}, back, theme::Slate));
            AddMusicSwitch(modal_, {777, 175}, {188, 55});
        } else {
            Text(modal_, snapshot_->won ? "今日目标达成！" : "收餐了，再接再厉", 640, 520, 39,
                 snapshot_->won ? theme::Lake : theme::Orange);
            FitText(Text(modal_, std::to_string(snapshot_->score) + " 分   /   目标 " +
                         std::to_string(snapshot_->target_score) + " 分", 640, 448, 35), 610);
            // 总分已含奖励，结算只说明来源，不在展示层再次加分。
            const bool completed = snapshot_->mission_completed;
            const std::string result = completed ?
                "任务完成，已含 +" + std::to_string(kMissionBonus) + " 分" : "任务未完成";
            FitText(Text(modal_, rendered_level_->mission_name + "  ·  " + result, 640, 390, 24,
                         completed ? theme::Lake : theme::Slate), 640);
            Text(modal_, guest ? "等待房主再开一局，或返回菜单" : "营业结束，可再来一局或更换校区",
                 640, 339, 21, theme::Slate);
            // 最佳成绩按校区保存；只在本局结算时比较一次，不参与联机判定。
            const std::string best_key = "best_score_" +
                std::to_string(static_cast<int>(snapshot_->level_id));
            auto* prefs = UserDefault::getInstance();
            const int previous_best = prefs->getIntegerForKey(best_key.c_str(), 0);
            const bool new_best = snapshot_->score > previous_best;
            const int best = new_best ? snapshot_->score : previous_best;
            if (new_best) {
                prefs->setIntegerForKey(best_key.c_str(), best);
                prefs->flush();
            }
            FitText(Text(modal_, new_best ? "新纪录！最佳成绩 " + std::to_string(best) + " 分"
                                         : "最佳成绩 " + std::to_string(best) + " 分",
                         640, 300, 22, new_best ? theme::Orange : theme::Slate), 610);
            if (!guest) modal_->addChild(Button::Create("再来一局", {365, 219}, {256, 68},
                [this] { Restart(); }, theme::Lake));
            modal_->addChild(Button::Create("返回菜单", {guest ? 512.f : 659.f, 219}, {256, 68}, back));
        }
    }
    // 初次创建大厅时也要显示地址，不能等待下一条准备消息才更新。
    if (phase == Phase::Lobby) {
        std::string detail;
        for (const Player& p : snapshot_->players) {
            detail += p.name + (p.id == player_id_ ? "（你）" : "") +
                (!p.connected ? "   等待加入\n" : p.ready ? "   已准备\n" : "   未准备\n");
            if (p.id == player_id_) lobby_ready_->SetText(p.ready ? "取消准备" : "准备");
        }
        if (!error_.empty()) detail += error_;
        else if (guest) detail += "已加入 " + host_address_ + "，双方准备后房主开局";
        else detail += "伙伴输入 " + local_ip_ + " 加入   ·   端口 47077";
        modal_detail_->setString(detail);
        FitText(modal_detail_, 689);
    }
}

void KitchenScene::Restart() {
    // 重置统一回到 Lobby。单人席位默认已准备，直接开局；联机留在大厅等待双方。
    if (Send("restart").accepted && mode_ == PlayMode::Solo) Send("start");
}

ActionResult KitchenScene::Send(const std::string& action, bool flag, float x, float y) {
    if (action == "interact" && !route_.empty()) {
        CancelRoute();
        return ActionResult::Ok();
    }
    Command command{action, sequence_++, x, y, flag};
    if (mode_ == PlayMode::Guest) {
        if (!connected_) return ActionResult::Reject(RejectCode::InvalidPlayer, "尚未连接");
        transport_.SendCommand(command);
        return ActionResult::Ok();  // 已入队，最终结果由房主的 ack 和快照决定。
    }
    if (!room_) return ActionResult::Reject(RejectCode::WrongPhase, "房间正在初始化");
    const auto before = snapshot_;
    const ActionResult result = room_->Apply(player_id_, command);
    if (action != "move") {
        snapshot_ = room_->Snapshot();
        RefreshView();
        GameAudio::PlaySnapshotDelta(before ? &*before : nullptr, *snapshot_);
        if (!result.accepted) GameAudio::PlayError();
        if (!result.accepted || action == "interact") Notify(result.message);
    }
    return result;
}

void KitchenScene::SendMovement(const Vec2& direction, bool force) {
    if (!CanPlay()) return;
    // 连续拖动合并细微变化，起步、键盘转向和松手绕开限频。
    if (!force && ((mode_ == PlayMode::Guest && resend_timer_ > 0) ||
                   (direction - last_sent_direction_).lengthSquared() < 0.0025F)) return;
    resend_timer_ = 0.04F;
    last_sent_direction_ = direction;
    const bool sprint = route_.empty() && direction != Vec2::ZERO &&
                        (keys_.count(Key::KEY_SHIFT) || keys_.count(Key::KEY_RIGHT_SHIFT));
    Send("move", sprint, direction.x, direction.y);
}

void KitchenScene::Notify(const std::string& text) {
    if (text.empty() || text == "操作成功") return;
    notice_timer_ = 2.f;
    const bool overlay = modal_ != nullptr;
    notice_->setVisible(overlay);
    Label* label = overlay ? notice_ : event_label_;
    label->setString(text);
    FitText(label, 854);
}

void KitchenScene::OnServerMessage(const Json& value) {
    try {
        const std::string type = value.at("type").get<std::string>();
        if (type == "join_error") {
            connecting_ = connected_ = false;
            error_ = value.value("message", "无法加入房间");
            GameAudio::PlayError();
        } else if (type == "join_ok") {
            GameSnapshot incoming = SnapshotFromJson(value.at("state").at("snapshot"));
            const int seat = value.at("player_id").get<int>();
            const std::string token = value.at("token").get<std::string>();
            if (seat != 1 || incoming.players.size() != 2 || token.empty()) {
                throw std::invalid_argument("Invalid guest seat");
            }
            // 先完成全部校验，才替换当前快照和上次成功连接的凭据。
            sequence_ = std::max(sequence_, value.value("last_sequence", uint64_t{0}) + 1);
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
            if (!value.value("accepted", false)) {
                Notify(value.value("message", "操作被拒绝"));
                GameAudio::PlayError();
            }
        } else if (type == "pong") {
            const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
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
    if (transport_errors_.size() >= 16) transport_errors_.pop_front();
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
    for (const auto& value : incoming) OnServerMessage(value);
    for (const auto& error : errors) {
        if (mode_ != PlayMode::Guest) {
            Notify(error);
            GameAudio::PlayError();
            continue;
        }
        if (connected_ && snapshot_ &&
            (snapshot_->phase == Phase::Playing || snapshot_->phase == Phase::Paused)) {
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
        if (notice_timer_ <= 0) notice_->setVisible(false);
    }
    if (mode_ != PlayMode::Solo) DrainNetwork(delta_seconds);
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
    if (snapshot_ && snapshot_->revision != last_rendered_revision_) RefreshView();
    refresh_timer_ += delta_seconds;
    if (refresh_timer_ >= 0.075F) {
        if (mode_ == PlayMode::Host) transport_.BroadcastSnapshots();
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
        if (mode_ == PlayMode::Host) transport_.BroadcastSnapshots();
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
