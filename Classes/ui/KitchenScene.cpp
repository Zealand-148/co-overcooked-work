#include "KitchenScene.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "core/Recipe.h"
#include "ui/MainScene.h"

USING_NS_CC;

namespace kitchen::ui {

namespace {

struct RuntimeRequest {
    LevelId level{LevelId::SunnyKitchen};
    bool coop{false};
    std::string host;
    bool reconnect{false};
};
RuntimeRequest request;

Color4F station_color(StationType type) {
    switch (type) {
        case StationType::TomatoSource: return Color4F(0.78F, 0.34F, 0.27F, 1);
        case StationType::OnionSource: return Color4F(0.70F, 0.51F, 0.72F, 1);
        case StationType::ChickenSource: return Color4F(0.82F, 0.63F, 0.38F, 1);
        case StationType::PlateSource: return Color4F(0.43F, 0.63F, 0.71F, 1);
        case StationType::CuttingBoard: return Color4F(0.66F, 0.47F, 0.30F, 1);
        case StationType::Stove: return Color4F(0.38F, 0.40F, 0.43F, 1);
        case StationType::Assembly: return Color4F(0.37F, 0.61F, 0.52F, 1);
        case StationType::Serving: return Color4F(0.85F, 0.62F, 0.23F, 1);
        case StationType::Trash: return Color4F(0.43F, 0.47F, 0.45F, 1);
    }
    return Color4F::GRAY;
}

std::string station_mark(StationType type) {
    switch (type) {
        case StationType::TomatoSource: return "番";
        case StationType::OnionSource: return "洋";
        case StationType::ChickenSource: return "鸡";
        case StationType::PlateSource: return "盘";
        case StationType::CuttingBoard: return "切";
        case StationType::Stove: return "灶";
        case StationType::Assembly: return "组";
        case StationType::Serving: return "出";
        case StationType::Trash: return "弃";
    }
    return "?";
}

std::string format_time(float seconds) {
    const int whole = std::max(0, static_cast<int>(std::ceil(seconds)));
    return std::to_string(whole / 60) + ":" + (whole % 60 < 10 ? "0" : "") +
           std::to_string(whole % 60);
}

}  // namespace

Scene* KitchenScene::Create(LevelId level, bool coop, const std::string& host, bool reconnect) {
    request = {level, coop, host, reconnect};
    KitchenScene* scene = new (std::nothrow) KitchenScene();
    if (scene != nullptr && scene->init()) {
        scene->autorelease();
        return scene;
    }
    delete scene;
    return nullptr;
}

bool KitchenScene::init() {
    if (!Scene::init()) return false;
    BuildInterface();
    StartRuntime();
    scheduleUpdate();
    return true;
}

void KitchenScene::StartRuntime() {
    if (request.host.empty() || (!IsValidIpv4(request.host) && request.coop)) {
        mode_ = request.coop ? PlayMode::Host : PlayMode::Solo;
    } else {
        mode_ = PlayMode::Guest;
    }
    requested_level_ = request.level;
    use_saved_token_ = request.reconnect;
    host_address_ = request.host;
    ShowLocalIpv4([this](const std::string& ip) {
        local_ip_ = ip;
        if (room_ != nullptr && request.coop) RefreshPhaseOverlay();
    });
    if (mode_ == PlayMode::Guest) {
        connected_ = false;
        ConnectGuest();
        return;
    }
    room_ = std::make_unique<RoomController>(requested_level_, mode_ == PlayMode::Host);
    snapshot_ = room_->Snapshot();
    last_rendered_revision_ = snapshot_->revision;
    // Solo mode needs no lobby handshake; co-op keeps the ready/start gates.
    if (mode_ == PlayMode::Solo) Send("start");
    if (mode_ == PlayMode::Host) {
        const bool started = transport_.StartHost(
            kDefaultPort,
            [this](const std::string& name, const std::string& token) {
                return room_->Join(name, token);
            },
            [this](int player_id, const Command& command) {
                const ActionResult result = room_->Apply(player_id, command);
                return Json{{"protocol", kProtocolVersion}, {"type", "ack"},
                            {"sequence", command.sequence}, {"accepted", result.accepted},
                            {"code", static_cast<int>(result.code)}, {"message", result.message}};
            },
            [this](int player_id) { room_->MarkConnected(player_id, false); },
            [this] { return room_->SnapshotMessage(); },
            [this](const std::string& error) { OnTransportError(error); });
        if (!started) Notify("端口 47077 被占用，请先停止旧房间或重启游戏");
    }
    RefreshView();
}

void KitchenScene::ConnectGuest() {
    connected_ = false;
    last_sent_direction_ = {999, 999};
    if (use_saved_token_) {
        token_ = UserDefault::getInstance()->getStringForKey("lan_reconnect_token");
        host_address_ = UserDefault::getInstance()->getStringForKey("lan_last_host", host_address_);
    }
    Notify(token_.empty() ? "正在连接房主..." : "正在恢复当前席位...");
    transport_.StartClient(
        host_address_, kDefaultPort, token_, "伙伴",
        [this](const Json& value) {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            if (network_messages_.size() >= 64) network_messages_.pop_front();
            network_messages_.push_back(value);
        },
        [this](const std::string& error) { OnTransportError(error); });
}

void KitchenScene::BuildInterface() {
    LayerColor* background = LayerColor::create(Color4B(238, 234, 221, 255), 1280, 720);
    background->setPosition({0, 0});
    addChild(background);
    Panel(this, 0, 611, 1280, 109, Color4F(0.20F, 0.20F, 0.21F, 1));
    score_label_ = Text(this, "分数 0 / 0", 32, 680, 29, Color3B(255, 219, 132), TextHAlignment::LEFT);
    time_label_ = Text(this, "--:--", 34, 637, 30, Color3B::WHITE, TextHAlignment::LEFT);
    orders_root_ = Node::create();
    addChild(orders_root_, 4);
    pause_button_ = Button::Create("暂停", {1142, 645}, {104, 52}, [this] { Send("pause", true); },
                                    Color3B(163, 105, 64));
    addChild(pause_button_, 4);

    const Recipe& soup = RecipeBook::Get(RecipeId::TomatoSoup);
    const Recipe& chicken = RecipeBook::Get(RecipeId::FriedChicken);
    const Recipe& vegetables = RecipeBook::Get(RecipeId::GardenVegetables);
    const std::vector<std::pair<const Recipe*, float>> cards{{&soup, 456}, {&chicken, 312}, {&vegetables, 168}};
    for (const auto& [recipe, y] : cards) {
        Panel(this, 14, y, 186, 132, Color4F(1, 0.99F, 0.95F, 1), Color4F(0.78F, 0.73F, 0.63F, 1));
        Text(this, recipe->name, 26, y + 104, 22, Color3B(137, 72, 46), TextHAlignment::LEFT);
        Text(this, std::to_string(recipe->points) + " 分", 26, y + 73, 18,
             Color3B(81, 134, 103), TextHAlignment::LEFT);
        Label* instruction = Text(this, recipe->instructions, 26, y + 32, 16,
                                  Color3B(102, 86, 69), TextHAlignment::LEFT);
        instruction->setDimensions(162, 54);
        instruction->setLineHeight(20);
    }

    static_map_ = Node::create();
    addChild(static_map_, 1);
    dynamic_map_ = Node::create();
    addChild(dynamic_map_, 2);
    Panel(this, 1054, 450, 210, 144, Color4F(1, 0.99F, 0.95F, 1));
    role_label_ = Text(this, "本局角色", 1069, 574, 19, Color3B(156, 96, 51), TextHAlignment::LEFT);
    held_label_ = Text(this, "空手", 1159, 511, 22);
    held_label_->setDimensions(190, 76);
    held_label_->setLineHeight(27);
    event_label_ = Text(this, "欢迎来到厨房", 1159, 352, 19, Color3B(87, 76, 65));
    event_label_->setDimensions(192, 140);
    event_label_->setLineHeight(25);
    network_label_ = Text(this, "单人模式", 1159, 253, 18, Color3B(76, 111, 123));
    network_label_->setDimensions(192, 62);
    action_button_ = Button::Create("交互", {1069, 33}, {180, 80}, [this] { Send("interact"); },
                                     Color3B(196, 94, 54));
    addChild(action_button_, 4);
    reconnect_button_ = Button::Create("重连", {1069, 33}, {180, 80}, [this] {
        use_saved_token_ = true;
        ConnectGuest();
    }, Color3B(54, 133, 112));
    reconnect_button_->setVisible(false);
    // Above the modal overlay (z=20): a guest who drops while the pause or
    // result panel is open must still be able to reach "重连".
    addChild(reconnect_button_, 30);
    Button* menu = Button::Create("返回菜单", {1079, 122}, {160, 44}, [this] { ReturnToMenu(false); },
                                   Color3B(107, 106, 96));
    addChild(menu, 4);
    Text(this, "左下移动 · 靠近工位后点交互", 771, 143, 19, Color3B(99, 92, 80));

    joystick_base_ = DrawNode::create();
    joystick_base_->drawSolidCircle({103, 75}, 64, 0, 48, Color4F(0.38F, 0.39F, 0.41F, 0.36F));
    addChild(joystick_base_, 5);
    joystick_stick_ = DrawNode::create();
    joystick_stick_->drawSolidCircle(Vec2::ZERO, 43, 0, 48, Color4F(0.28F, 0.30F, 0.34F, 0.8F));
    joystick_stick_->setPosition({103, 75});
    addChild(joystick_stick_, 6);
    EventListenerTouchOneByOne* joystick = EventListenerTouchOneByOne::create();
    joystick->setSwallowTouches(true);
    joystick->onTouchBegan = [this](Touch* touch, Event*) {
        if (joystick_touch_id_ >= 0 || !snapshot_ || snapshot_->phase != Phase::Playing ||
            (mode_ == PlayMode::Guest && !connected_)) return false;
        const Vec2 point = touch->getLocation();
        if (point.distance(Vec2(103, 75)) > 90) return false;
        joystick_touch_id_ = touch->getID();
        return true;
    };
    joystick->onTouchMoved = [this](Touch* touch, Event*) {
        if (touch->getID() != joystick_touch_id_) return;
        Vec2 offset = touch->getLocation() - Vec2(103, 75);
        if (offset.length() > 55) offset.normalize(), offset *= 55;
        joystick_direction_ = offset / 55;
        joystick_stick_->setPosition(Vec2(103, 75) + offset);
        joystick_stick_->setColor(Color3B(236, 170, 84));
    };
    auto end = [this](Touch* touch, Event*) {
        if (touch->getID() != joystick_touch_id_) return;
        joystick_touch_id_ = -1;
        joystick_direction_ = Vec2::ZERO;
        joystick_stick_->setPosition({103, 75});
        joystick_stick_->setColor(Color3B(72, 78, 87));
        SendMovement(Vec2::ZERO, true);
    };
    joystick->onTouchEnded = end;
    joystick->onTouchCancelled = end;
    _eventDispatcher->addEventListenerWithSceneGraphPriority(joystick, this);
}

void KitchenScene::RebuildMap() {
    if (!snapshot_) return;
    const KitchenLevel level = BuildLevel(snapshot_->level_id);
    static_map_->removeAllChildren();
    Panel(static_map_, world_origin_.x - 9, world_origin_.y - 9, level.world_size.x * world_scale_ + 18,
          level.world_size.y * world_scale_ + 18, Color4F(0.38F, 0.28F, 0.21F, 1));
    Panel(static_map_, world_origin_.x, world_origin_.y, level.world_size.x * world_scale_,
          level.world_size.y * world_scale_, Color4F(0.98F, 0.94F, 0.82F, 1));
    for (const kitchen::Rect& wall : level.walls) {
        const Vec2 origin(world_origin_.x + (wall.center.x - wall.half_size.x) * world_scale_,
                          world_origin_.y + (wall.center.y - wall.half_size.y) * world_scale_);
        Panel(static_map_, origin.x, origin.y, wall.half_size.x * 2 * world_scale_,
              wall.half_size.y * 2 * world_scale_, Color4F(0.68F, 0.52F, 0.39F, 1),
              Color4F(0.42F, 0.33F, 0.25F, 1));
    }
    for (const Station& station : snapshot_->stations) {
        const Vec2 location(world_origin_.x + station.center.x * world_scale_,
                            world_origin_.y + station.center.y * world_scale_);
        const float width = station.half_size.x * 2 * world_scale_;
        const float height = station.half_size.y * 2 * world_scale_;
        Panel(static_map_, location.x - width / 2, location.y - height / 2, width, height,
              station_color(station.type), Color4F(0.36F, 0.31F, 0.26F, 1));
        Text(static_map_, station_mark(station.type), location.x, location.y + 5, 27, Color3B::WHITE);
        Text(static_map_, StationName(station.type), location.x, location.y + height / 2 + 12, 16,
             Color3B(86, 66, 50));
    }
    rendered_level_ = snapshot_->level_id;
}

void KitchenScene::RefreshView() {
    if (!snapshot_) {
        event_label_->setString("正在连接房间并校验最新状态...");
        return;
    }
    const GameSnapshot& state = *snapshot_;
    if (!rendered_level_.has_value() || *rendered_level_ != state.level_id) RebuildMap();
    score_label_->setString("得分 " + std::to_string(state.score) + " / " + std::to_string(state.target_score));
    time_label_->setString(format_time(state.remaining_seconds));
    time_label_->setTextColor(state.remaining_seconds < 30 ? Color4B(255, 130, 103, 255)
                                                           : Color4B::WHITE);
    role_label_->setString(mode_ == PlayMode::Solo ? "单人主厨" : player_id_ == 0 ? "P1 房主（蓝色）" : "P2 伙伴（橙色）");
    orders_root_->removeAllChildren();
    for (size_t i = 0; i < state.orders.size(); ++i) {
        const Order& order = state.orders[i];
        const float x = 260 + i * 222;
        const bool expiring = order.remaining_seconds < 12;
        Panel(orders_root_, x, 611, 211, 100, Color4F(1, 0.97F, 0.9F, 1));
        Panel(orders_root_, x, 611, 6, 100, Color4F(expiring ? 0.85F : 0.36F,
                                                   expiring ? 0.27F : 0.65F, 0.22F, 1));
        const Recipe& recipe = RecipeBook::Get(order.recipe);
        Text(orders_root_, recipe.name, x + 14, 688, 21, Color3B(102, 62, 43), TextHAlignment::LEFT);
        Text(orders_root_, format_time(order.remaining_seconds), x + 198, 688, 20,
             expiring ? Color3B(202, 64, 46) : Color3B(54, 118, 91), TextHAlignment::RIGHT);
        // PDF: order cards must expose the ingredients and the required processing.
        Label* brief = Text(orders_root_, recipe.brief, x + 14, 659, 13,
                           Color3B(116, 96, 79), TextHAlignment::LEFT);
        brief->setDimensions(184, 32);
        brief->setLineHeight(16);
        Text(orders_root_, "#" + std::to_string(order.id) + " / " +
             std::to_string(recipe.points) + "分", x + 14, 630, 15,
             Color3B(122, 109, 95), TextHAlignment::LEFT);
    }
    const auto mine = std::find_if(state.players.begin(), state.players.end(),
                                   [this](const Player& player) { return player.id == player_id_; });
    held_label_->setString(mine == state.players.end() ? "等待恢复席位" : DescribeItem(
        mine->held_item.has_value() ? &*mine->held_item : nullptr));
    dynamic_map_->removeAllChildren();
    Vec2 nearest_hint;
    float nearest_distance = 99999;
    if (mine != state.players.end()) {
        for (const Station& station : state.stations) {
            const Vec2 location(world_origin_.x + station.center.x * world_scale_,
                                world_origin_.y + station.center.y * world_scale_);
            const float width = station.half_size.x * 2 * world_scale_;
            const float height = station.half_size.y * 2 * world_scale_;
            if (station.item.has_value()) {
                Label* content = Text(dynamic_map_, DescribeItem(&*station.item), location.x,
                                      location.y - height / 2 + 13, 13,
                                      station.item->IsBurnt() ? Color3B(255, 110, 82) : Color3B::WHITE);
                content->setDimensions(width + 24, 30);
            }
            if ((station.type == StationType::CuttingBoard || station.type == StationType::Stove) &&
                station.item.has_value()) {
                float maximum = kCookSeconds;
                if (station.type == StationType::CuttingBoard) maximum = kCutSeconds;
                else if (station.item->heat == HeatState::Cooked ||
                         station.elapsed >= kCookSeconds) maximum = kBurnSeconds;
                const float ratio = std::clamp(station.elapsed / maximum, 0.0F, 1.0F);
                const float bar_x = location.x - width / 2 + 4;
                Panel(dynamic_map_, bar_x, location.y + height / 2 + 1, width - 8, 7, Color4F(0.18F, 0.19F, 0.2F, 1));
                Panel(dynamic_map_, bar_x, location.y + height / 2 + 1, (width - 8) * ratio, 7,
                      Color4F(station.item->IsBurnt() ? 0.9F : 1.0F, station.item->IsBurnt() ? 0.2F : 0.75F, 0.22F, 1));
            }
            if (mine->connected) {
                const float dx = std::max(std::abs(mine->position.x - station.center.x) - station.half_size.x, 0.0F);
                const float dy = std::max(std::abs(mine->position.y - station.center.y) - station.half_size.y, 0.0F);
                const float distance = dx * dx + dy * dy;
                if (distance <= 42 * 42 && distance < nearest_distance) {
                    nearest_distance = distance;
                    nearest_hint = location;
                    DrawNode* outline = DrawNode::create();
                    const cocos2d::Rect frame(location.x - width / 2 - 4, location.y - height / 2 - 4,
                                             width + 8, height + 8);
                    outline->drawRect(frame.origin, frame.origin + frame.size, Color4F(1, 0.88F, 0.20F, 1));
                    dynamic_map_->addChild(outline);
                }
            }
        }
    }
    for (const Player& player : state.players) {
        const Vec2 position(world_origin_.x + player.position.x * world_scale_,
                            world_origin_.y + player.position.y * world_scale_);
        DrawNode* chef = DrawNode::create();
        const Color4F color = player.id == 0 ? Color4F(0.22F, 0.51F, 0.78F, 1)
                                              : Color4F(0.92F, 0.49F, 0.22F, 1);
        chef->drawSolidCircle(position, 17, 0, 32, color);
        chef->drawSolidCircle(position + Vec2(0, 19), 10, 0, 32, Color4F(0.95F, 0.80F, 0.63F, 1));
        chef->drawSolidRect(position + Vec2(-12, 29), position + Vec2(12, 26), Color4F::WHITE);
        chef->drawSolidRect(position + Vec2(-9, 31), position + Vec2(9, 38), Color4F::WHITE);
        if (!player.connected) chef->drawCircle(position, 22, 0, 32, false, Color4F(0.9F, 0.2F, 0.17F, 1));
        dynamic_map_->addChild(chef);
        Text(dynamic_map_, player.id == player_id_ ? "你" : player.name, position.x, position.y - 26, 16,
             player.connected ? Color3B(72, 58, 47) : Color3B(200, 65, 48));
    }
    if (!state.event_log.empty()) event_label_->setString(state.event_log.back());
    RefreshConnectionControls();
    RefreshNetworkStatus();
    RefreshPhaseOverlay();
}

// Connection state can change while the authoritative snapshot revision does
// not (a dropped guest receives no more snapshots), so button visibility must
// be refreshed on the cheap every-tick path instead of only in RefreshView().
void KitchenScene::RefreshConnectionControls() {
    if (network_label_ == nullptr || pause_button_ == nullptr ||
        action_button_ == nullptr || reconnect_button_ == nullptr) return;
    const bool playing = snapshot_.has_value() && snapshot_->phase == Phase::Playing;
    const bool guest = mode_ == PlayMode::Guest;
    const bool interactive = playing && (!guest || connected_);
    pause_button_->setVisible(interactive);
    action_button_->setVisible(interactive);
    reconnect_button_->setVisible(guest && snapshot_.has_value() && !connected_ &&
                                  !reconnect_expired_);
}

void KitchenScene::RefreshNetworkStatus() {
    if (network_label_ == nullptr) return;
    RefreshConnectionControls();
    if (mode_ == PlayMode::Solo) network_label_->setString("单人营业\n可直接开始");
    else if (mode_ == PlayMode::Host) network_label_->setString("局域网房主\n" + local_ip_ + " : 47077");
    else if (connected_) network_label_->setString("已连接 " + host_address_ + "\n延迟 " +
            (latency_ms_ < 0 ? "测量中" : std::to_string(latency_ms_) + " ms"));
    else if (reconnect_expired_) network_label_->setString("连接中断\n席位保留期已过，请返回菜单重新加入");
    else if (reconnect_seconds_ > 0.0F) network_label_->setString("连接中断\n席位恢复倒计时 " +
            std::to_string(static_cast<int>(std::ceil(reconnect_seconds_))) + " s");
    else network_label_->setString("连接中断\n点击重连恢复席位");
}

void KitchenScene::RefreshPhaseOverlay() {
    if (!snapshot_) return;
    const Phase phase = snapshot_->phase;
    if (rendered_phase_.has_value() && *rendered_phase_ == phase) {
        if (phase == Phase::Lobby && modal_detail_ != nullptr) {
            std::string detail;
            for (const Player& player : snapshot_->players) {
                detail += player.name + (player.connected ? "（在线）" : "（离线）") +
                          (player.ready ? " 已准备\n" : " 未准备\n");
            }
            if (mode_ == PlayMode::Host) detail += "伙伴输入 " + local_ip_ + " 加入，端口 47077";
            else if (mode_ == PlayMode::Guest) detail += "等待双方准备，由房主开始";
            modal_detail_->setString(detail);
        }
        return;
    }
    if (modal_ != nullptr) modal_->removeFromParent();
    modal_ = Node::create();
    addChild(modal_, 20);
    modal_detail_ = nullptr;
    lobby_ready_ = nullptr;
    lobby_start_ = nullptr;
    rendered_phase_ = phase;
    if (phase == Phase::Playing) return;
    AddModalShield(modal_, Color4B(33, 30, 27, phase == Phase::Lobby ? 115 : 190));
    Panel(modal_, 292, 128, 696, 486, Color4F(1.0F, 0.98F, 0.92F, 1));
    if (phase == Phase::Lobby) {
        // The guest does not know the host's map until join_ok arrives, so the
        // lobby title must come from the authoritative snapshot, not the request.
        Text(modal_, snapshot_->level_id == LevelId::SunnyKitchen ? "阳光小厨 · 营业准备" : "环岛餐厅 · 营业准备",
             640, 568, 35);
        modal_detail_ = Text(modal_, "", 640, 469, 24);
        lobby_ready_ = Button::Create("准备 / 取消准备", {380, 301}, {246, 67}, [this] {
            bool ready = false;
            if (snapshot_) {
                for (const Player& player : snapshot_->players) {
                    if (player.id == player_id_) ready = !player.ready;
                }
            }
            Send("ready", ready);
        }, Color3B(67, 133, 112));
        modal_->addChild(lobby_ready_, 25);
        if (mode_ != PlayMode::Guest) {
            lobby_start_ = Button::Create("开始营业", {666, 301}, {226, 67}, [this] { Send("start"); },
                                          Color3B(197, 95, 57));
            modal_->addChild(lobby_start_, 25);
        } else {
            Text(modal_, "等待房主开始营业", 776, 334, 21, Color3B(120, 104, 87));
        }
        Button* back = Button::Create("返回菜单", {515, 184}, {250, 55}, [this] { ReturnToMenu(false); },
                                       Color3B(111, 108, 99));
        modal_->addChild(back, 25);
    } else if (phase == Phase::Paused) {
        Text(modal_, "营业已暂停", 640, 534, 42);
        Text(modal_, "关卡、订单及加工计时全部停止", 640, 473, 24, Color3B(115, 97, 78));
        Button* resume = Button::Create("继续营业", {373, 335}, {245, 68}, [this] { Send("pause", false); },
                                         Color3B(66, 134, 109));
        modal_->addChild(resume, 25);
        Button* restart = Button::Create("重新开始", {655, 335}, {245, 68}, [this] { Send("restart"); },
                                          Color3B(191, 96, 55));
        modal_->addChild(restart, 25);
        Button* back = Button::Create("返回菜单", {515, 191}, {250, 56}, [this] { ReturnToMenu(false); },
                                       Color3B(111, 108, 99));
        modal_->addChild(back, 25);
    } else {
        Text(modal_, snapshot_->won ? "营业目标达成" : "营业结束 · 继续加油", 640, 529, 41,
             snapshot_->won ? Color3B(47, 133, 99) : Color3B(175, 86, 52));
        Text(modal_, "本局得分  " + std::to_string(snapshot_->score) + " / 目标 " +
             std::to_string(snapshot_->target_score), 640, 449, 29);
        Text(modal_, "已完成一局，可以重新挑战或选择其他厨房", 640, 397, 21, Color3B(115, 99, 80));
        Button* restart = Button::Create("再来一局", {373, 277}, {245, 68}, [this] { Send("restart"); },
                                          Color3B(66, 134, 109));
        modal_->addChild(restart, 25);
        Button* back = Button::Create("返回菜单", {655, 277}, {245, 68}, [this] { ReturnToMenu(false); },
                                       Color3B(191, 96, 55));
        modal_->addChild(back, 25);
    }
}

ActionResult KitchenScene::Send(const std::string& action, bool flag, float x, float y) {
    Command command{action, sequence_++, x, y, flag};
    if (mode_ == PlayMode::Guest) {
        if (!connected_) {
            const ActionResult result = ActionResult::Reject(RejectCode::InvalidPlayer, "尚未连接，请先重连");
            Notify(result.message);
            return result;
        }
        transport_.SendCommand(command);
        return ActionResult::Ok();
    }
    if (room_ == nullptr) return ActionResult::Reject(RejectCode::WrongPhase, "房间正在初始化");
    const ActionResult result = room_->Apply(player_id_, command);
    Notify(result.message);
    snapshot_ = room_->Snapshot();
    last_rendered_revision_ = snapshot_->revision;
    RefreshView();
    return result;
}

void KitchenScene::SendMovement(const Vec2& direction, bool force) {
    if (!force && (direction - last_sent_direction_).lengthSquared() < 0.005F) return;
    if (resend_timer_ > 0 && !force) return;
    resend_timer_ = 0.06F;
    last_sent_direction_ = direction;
    if (!snapshot_ || snapshot_->phase != Phase::Playing) return;
    if (mode_ == PlayMode::Guest && !connected_) return;
    Send("move", false, direction.x, direction.y);
}

void KitchenScene::Notify(const std::string& text) {
    if (event_label_ != nullptr && !text.empty() && text != "操作成功") event_label_->setString(text);
}

void KitchenScene::OnServerMessage(const Json& value) {
    const std::string type = value.value("type", "");
    try {
        if (type == "join_error") {
            Notify(value.value("message", "无法加入房间"));
            connected_ = false;
        } else if (type == "join_ok") {
            token_ = value.at("token").get<std::string>();
            player_id_ = value.at("player_id").get<int>();
            connected_ = true;
            UserDefault::getInstance()->setStringForKey("lan_reconnect_token", token_);
            UserDefault::getInstance()->setStringForKey("lan_last_host", host_address_);
            snapshot_ = SnapshotFromJson(value.at("state").at("snapshot"));
            // A fresh scene or a restarted app counts from 1 again, so continue
            // above the seat's last consumed sequence reported by the host.
            sequence_ = std::max(sequence_, value.value("last_sequence", uint64_t{0}) + 1);
            reconnect_seconds_ = 0.0F;
            reconnect_expired_ = false;
            last_rendered_revision_ = UINT64_MAX;
            Notify(value.value("message", "已加入"));
        } else if (type == "snapshot") {
            GameSnapshot incoming = SnapshotFromJson(value.at("snapshot"));
            if (!snapshot_ || incoming.revision >= snapshot_->revision) {
                snapshot_ = std::move(incoming);
                reconnect_seconds_ = value.value("reconnect_seconds", 0.0F);
            }
        } else if (type == "ack") {
            if (!value.value("accepted", false)) Notify(value.value("message", "操作被拒绝"));
        } else if (type == "pong") {
            const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            const int64_t sent = value.value("time", now);
            latency_ms_ = static_cast<int>(std::clamp<int64_t>(now - sent, 0, 9999));
        }
    } catch (const std::exception&) {
        connected_ = false;
        Notify("收到异常数据，已停止应用该状态，请重连");
    }
}

void KitchenScene::OnTransportError(const std::string& error) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (transport_errors_.size() >= 16) transport_errors_.pop_front();
    transport_errors_.push_back(error);
}

void KitchenScene::update(float delta_seconds) {
    resend_timer_ = std::max(0.0F, resend_timer_ - delta_seconds);
    {
        std::deque<Json> incoming;
        std::deque<std::string> errors;
        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            incoming.swap(network_messages_);
            errors.swap(transport_errors_);
        }
        for (const Json& value : incoming) OnServerMessage(value);
        for (const std::string& error : errors) {
            if (mode_ == PlayMode::Guest) {
                // The host keeps the seat for a fixed retention period. A
                // disconnected guest no longer receives snapshots, so it has to
                // run its own visible countdown from the moment it drops.
                if (connected_ && snapshot_ &&
                    (snapshot_->phase == Phase::Playing || snapshot_->phase == Phase::Paused)) {
                    reconnect_seconds_ = kReconnectRetentionSeconds;
                    reconnect_expired_ = false;
                }
                connected_ = false;
            }
            Notify(error);
        }
        if (mode_ == PlayMode::Guest && !connected_ && reconnect_seconds_ > 0.0F) {
            reconnect_seconds_ = std::max(0.0F, reconnect_seconds_ - delta_seconds);
            if (reconnect_seconds_ == 0.0F) reconnect_expired_ = true;
        }
    }
    if (room_ != nullptr) {
        room_->Tick(delta_seconds);
        // Only copy the authoritative snapshot when the revision moved on;
        // a paused/lobby frame must not re-copy the whole state for nothing.
        if (!snapshot_ || room_->Revision() != snapshot_->revision) {
            snapshot_ = room_->Snapshot();
        }
    }
    SendMovement(joystick_direction_);
    refresh_timer_ += delta_seconds;
    if (refresh_timer_ >= 0.075F) {
        if (mode_ == PlayMode::Host) transport_.BroadcastSnapshots();
        // Cheap labels (latency, reconnect countdown) refresh every tick,
        // but the heavy node rebuild only runs when the state really moved.
        RefreshNetworkStatus();
        const uint64_t view_revision = snapshot_ ? snapshot_->revision : UINT64_MAX;
        if (view_revision != last_rendered_revision_) {
            RefreshView();
            last_rendered_revision_ = view_revision;
        }
        refresh_timer_ = 0.0F;
    }
}

void KitchenScene::PauseFromLifecycle() {
    SendMovement(Vec2::ZERO, true);
    if (mode_ != PlayMode::Guest && room_ != nullptr && snapshot_ && snapshot_->phase == Phase::Playing) {
        Send("pause", true);
        if (mode_ == PlayMode::Host) transport_.BroadcastSnapshots();
    }
}

void KitchenScene::ReturnToMenu(bool clear_saved_session) {
    if (clear_saved_session || mode_ != PlayMode::Guest) {
        UserDefault::getInstance()->setStringForKey("lan_reconnect_token", "");
    }
    transport_.Stop();
    Director::getInstance()->replaceScene(MainScene::Create());
}

void KitchenScene::onExit() {
    unscheduleUpdate();
    transport_.Stop();
    room_.reset();
    Scene::onExit();
}

}  // namespace kitchen::ui
