#include "KitchenScene.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "core/Recipe.h"
#include "ui/MainScene.h"
#include "ui/KitchenArt.h"
#include "ui/TongjiTheme.h"

USING_NS_CC;

namespace kitchen::ui {

namespace {

struct RuntimeRequest {
    LevelId level{LevelId::SunnyKitchen};
    bool coop{false};
    std::string host;
    bool reconnect{false};
    bool anniversary{false};
};
RuntimeRequest request;

std::string format_time(float seconds) {
    const int whole = std::max(0, static_cast<int>(std::ceil(seconds)));
    return std::to_string(whole / 60) + ":" + (whole % 60 < 10 ? "0" : "") +
           std::to_string(whole % 60);
}

}  // namespace

Scene* KitchenScene::Create(LevelId level, bool coop, const std::string& host, bool reconnect,
                            bool anniversary) {
    request = {level, coop, host, reconnect, anniversary};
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
    if (mode_ == PlayMode::Host) {
        ShowLocalIpv4([this](const std::string& ip) {
            local_ip_ = ip;
            if (room_ != nullptr) RefreshPhaseOverlay();
        });
    }
    if (mode_ == PlayMode::Guest) {
        connected_ = false;
        ConnectGuest();
        return;
    }
    room_ = std::make_unique<RoomController>(requested_level_, mode_ == PlayMode::Host, request.anniversary);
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
        token_ = ReadSetting("lan_reconnect_token");
        host_address_ = ReadSetting("lan_last_host", host_address_);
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
    const auto left = TextHAlignment::LEFT;
    Panel(this, 0, 0, 1280, 720, Rgba(kBlueDeep));
    Panel(this, 0, 607, 1280, 113, Rgba(kNight));
    Panel(this, 0, 605, 1280, 2, Rgba(kGold, .75F));
    time_label_ = Text(this, "--:--", 26, 675, 38, kCream, left);
    score_label_ = Text(this, "", 27, 632, 19, kGold, left);
    for (size_t i = 0; i < tickets_.size(); ++i) {
        auto& ticket = tickets_[i];
        ticket.root = Node::create();
        addChild(ticket.root, 4);
        ticket.root->setPosition({201 + 228.F * i, 617});
        Panel(ticket.root, 0, 0, 217, 94, Rgba(kPaper), Rgba(kBluePale));
        ticket.name = Text(ticket.root, "", 11, 73, 21, kInk, left);
        ticket.time = Text(ticket.root, "", 206, 73, 20, kTeal, TextHAlignment::RIGHT);
        ticket.brief = Text(ticket.root, "", 11, 46, 15, kMuted, left);
        ticket.points = Text(ticket.root, "", 11, 22, 15, kBlue, left);
        ticket.progress = DrawNode::create();
        ticket.root->addChild(ticket.progress);
        ticket.root->setVisible(false);
    }
    pause_button_ = Button::Create("暂停", {1137, 638}, {116, 55}, [this] { Send("pause", true); }, kBlueSoft);
    addChild(pause_button_, 4);
    static_map_ = Node::create();
    addChild(static_map_, 1);
    dynamic_map_ = Node::create();
    addChild(dynamic_map_, 2);
    InstallChefCamera(this);
    for (int id = 0; id < 2; ++id) {
        auto& avatar = avatars_[id];
        avatar.chef = Chef3D::Create(id);
        addChild(avatar.chef);
        avatar.shadow = DrawNode::create();
        avatar.shadow->drawSegment({-9, 0}, {9, 0}, 9, Color4F(.18F, .13F, .1F, .36F));
        addChild(avatar.shadow, 3);
        avatar.tag = Text(this, "", 0, 0, 14, kInk);
        avatar.chef->setVisible(false);
        avatar.shadow->setVisible(false);
    }
    Panel(this, 1032, 377, 226, 211, Rgba(kPaper));
    role_label_ = Text(this, "主厨", 1145, 552, 22, kInk);
    bonus_label_ = Text(this, "", 1145, 529, 15, kSakuraDeep);
    Text(this, "手持物品", 1145, 506, 15, kBlue);
    held_label_ = Text(this, "空手", 1145, 449, 21, kInk);
    held_label_->setDimensions(204, 103);
    event_label_ = Text(this, "欢迎来到厨房", 1145, 316, 19, kCoral);
    event_label_->setDimensions(210, 99);
    network_label_ = Text(this, "单人模式", 1145, 228, 15, kMuted);
    network_label_->setDimensions(215, 68);
    action_button_ = Button::Create("交互", {1032, 99}, {226, 68}, [this] { Send("interact"); }, kCoral);
    addChild(action_button_, 4);
    reconnect_button_ = Button::Create("重连", {1032, 99}, {226, 68}, [this] {
        use_saved_token_ = true;
        ConnectGuest();
    }, kTeal);
    reconnect_button_->setVisible(false);
    addChild(reconnect_button_, 30);
    addChild(Button::Create("返回菜单", {1032, 26}, {226, 52}, [this] { ReturnToMenu(); }, kSlate), 4);
    hint_ = Text(this, "", 815, 34, 20, kGold);
#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
    Text(this, "WASD / 方向键   移动       E / 空格   交互       Esc   暂停", 29, 34, 19, kCream, left);
    using Key = EventKeyboard::KeyCode;
    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](Key key, Event*) {
        if (!snapshot_ || !connected_ || !keys_.insert(key).second) return;
        const auto phase = snapshot_->phase;
        if (key == Key::KEY_ESCAPE && (phase == Phase::Playing || phase == Phase::Paused))
            Send("pause", phase == Phase::Playing);
        else if ((key == Key::KEY_E || key == Key::KEY_SPACE) && phase == Phase::Playing)
            Send("interact");
        else if (key == Key::KEY_R && mode_ != PlayMode::Guest &&
                 (phase == Phase::Paused || phase == Phase::Finished))
            Send("restart");
    };
    keyboard->onKeyReleased = [this](Key key, Event*) { keys_.erase(key); };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(keyboard, this);
    auto* focus = EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_UNFOCUSED,
                                              [this](EventCustom*) { PauseFromLifecycle(); });
    _eventDispatcher->addEventListenerWithSceneGraphPriority(focus, this);
#else
    Text(this, "左下移动  /  右下交互", 374, 57, 20, kCream);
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
#endif
}

void KitchenScene::ResetInput() {
    keys_.clear();
    joystick_direction_ = Vec2::ZERO;
    joystick_touch_id_ = -1;
    if (joystick_stick_) joystick_stick_->setPosition({103, 75});
    last_sent_direction_ = {999, 999};
    resend_timer_ = 0;
}

void KitchenScene::RebuildMap() {
    static_map_->removeAllChildren();
    DrawKitchen(static_map_, LevelForSession(snapshot_->level_id, snapshot_->anniversary),
                world_origin_, world_scale_);
    rendered_level_ = snapshot_->level_id;
    rendered_anniversary_ = snapshot_->anniversary;
}

void KitchenScene::UpdateOrders(const GameSnapshot& state) {
    for (size_t i = 0; i < tickets_.size(); ++i) {
        auto& ticket = tickets_[i];
        ticket.root->setVisible(i < state.orders.size());
        if (i >= state.orders.size()) continue;
        const auto& order = state.orders[i];
        const auto& recipe = RecipeBook::Get(order.recipe);
        const bool urgent = order.remaining_seconds < 12;
        const Color3B color = urgent ? kCoral : kTeal;
        ticket.name->setString(recipe.name);
        ticket.time->setString((urgent ? "! " : "") + format_time(order.remaining_seconds));
        ticket.time->setTextColor(Color4B(color));
        ticket.brief->setString(recipe.brief);
        ticket.points->setString("#" + std::to_string(order.id) + "     +" +
                                 std::to_string(recipe.points) + " 分");
        const float ratio = std::clamp(order.remaining_seconds / order.initial_seconds, 0.F, 1.F);
        ticket.progress->clear();
        ticket.progress->drawSolidRect({0, 0}, {217 * ratio, 6}, Color4F(color));
    }
}

void KitchenScene::UpdateChefs(float dt) {
    if (!snapshot_) return;
    const bool playing = snapshot_->phase == Phase::Playing;
    for (size_t i = 0; i < avatars_.size(); ++i) {
        auto& a = avatars_[i];
        const bool visible = playing && i < snapshot_->players.size();
        a.chef->setVisible(visible);
        a.shadow->setVisible(visible);
        a.tag->setVisible(visible && mode_ != PlayMode::Solo);
        if (!visible) continue;
        const Player& player = snapshot_->players[i];
        const Vec2 p = world_origin_ + Vec2(player.position.x, player.position.y) * world_scale_;
        a.shadow->setPosition(p - Vec2(0, 10));
        a.chef->setPosition(p + Vec2(0, 10));
        a.chef->Pose(dt, {player.direction.x, player.direction.y}, player.held_item.has_value());
        a.tag->setPosition(p - Vec2(0, 26));
        a.tag->setString(!player.connected ? "离线" : player.id == player_id_ ? "你" : "伙伴");
    }
}

void KitchenScene::UpdateStations(const GameSnapshot& state, const Player* mine) {
    dynamic_map_->removeAllChildren();
    const Station* nearest = nullptr;
    float best = std::numeric_limits<float>::max();
    for (const auto& station : state.stations) {
        const Vec2 p = world_origin_ + Vec2(station.center.x, station.center.y) * world_scale_;
        if (mine && mine->connected) {
            const float dx = std::max(std::abs(mine->position.x - station.center.x) - station.half_size.x, 0.F);
            const float dy = std::max(std::abs(mine->position.y - station.center.y) - station.half_size.y, 0.F);
            const float distance = DistanceSquared(mine->position, station.center);
            constexpr float range = kInteractRange - 24.F;
            if (dx * dx + dy * dy <= range * range && distance <= best) {
                nearest = &station;
                best = distance;
            }
        }
        if (!station.item) continue;
        const auto& item = *station.item;
        const bool processor = IsProcessorStation(station.type);
        const bool prep = IsPrepStation(station.type);
        const bool heated = IsHeatedStation(station.type);
        const float duration = ProcessorSeconds(station.type);
        const Color4F ready_red(.71F, .19F, .13F, 1);
        Color4F color = Rgba(kTeal);
        bool show_bar = false;
        float ratio = 0.F;
        std::string caption = DescribeItem(&item);
        if (processor) {
            const bool soybean_milk = station.type == StationType::SoyMilkMachine &&
                                      item.heat != HeatState::Raw;
            caption = soybean_milk ? "豆浆" : IngredientName(item.ingredient);
            if (prep) {
                if (item.IsBurnt()) {
                    caption += " 已焦";
                    color = ready_red;
                } else if (item.chopped) {
                    caption += station.type == StationType::Marinate ? " 已腌" : " 已切";
                    color = Rgba(kTeal);
                } else {
                    caption += " " + StationActionName(station.type);
                    color = Rgba(kBlue);
                    show_bar = true;
                    ratio = duration > 0.F ? station.elapsed / duration : 0.F;
                }
            } else if (heated) {
                if (item.IsBurnt()) {
                    caption += " 已焦";
                    color = ready_red;
                } else if (item.heat == HeatState::Cooked) {
                    caption += " 快取 " + std::to_string(static_cast<int>(
                        std::ceil(std::max(0.F, kBurnSeconds - station.elapsed))));
                    color = ready_red;
                    show_bar = true;
                    ratio = (kBurnSeconds - station.elapsed) / kBurnSeconds;
                } else {
                    caption += " " + StationActionName(station.type);
                    color = Color4F(.78F, .36F, .14F, 1);
                    show_bar = true;
                    ratio = duration > 0.F ? station.elapsed / duration : 0.F;
                }
            }
        }
        const float y = p.y + (station.center.y > 430 ? 8.F : 0.F);
        const float w = processor ? 104.F : 128.F;
        Panel(dynamic_map_, p.x - w/2, y - 15, w, 30, color);
        auto* label = Text(dynamic_map_, caption, p.x, y, 15, Color3B::WHITE);
        if (label->getContentSize().width > w - 6) label->setScale((w - 6) / label->getContentSize().width);
        if (show_bar && !item.IsBurnt())
            Panel(dynamic_map_, p.x - w/2, y + 15, w * std::clamp(ratio, 0.F, 1.F), 5, Rgba(kGold));
    }
    hint_->setString(nearest ? "当前工位   " + StationName(nearest->type) : "靠近工位进行操作");
    if (!nearest) return;
    const Vec2 p = world_origin_ + Vec2(nearest->center.x, nearest->center.y) * world_scale_;
    const Vec2 r = Vec2(nearest->half_size.x, nearest->half_size.y) * world_scale_ + Vec2(5, 6);
    auto* ring = DrawNode::create();
    dynamic_map_->addChild(ring, -1);
    for (float s : {-1.F, 1.F}) {
        ring->drawSegment(p + Vec2(-r.x, s*r.y), p + Vec2(r.x, s*r.y), 2, Color4F(1, .41F, .04F, 1));
        ring->drawSegment(p + Vec2(s*r.x, -r.y), p + Vec2(s*r.x, r.y), 2, Color4F(1, .41F, .04F, 1));
    }
}

void KitchenScene::RefreshView() {
    if (!snapshot_) {
        event_label_->setString("正在连接房间并校验最新状态...");
        return;
    }
    const GameSnapshot& state = *snapshot_;
    if (!rendered_level_.has_value() || *rendered_level_ != state.level_id ||
        !rendered_anniversary_.has_value() || *rendered_anniversary_ != state.anniversary) {
        RebuildMap();
    }
    score_label_->setString("得分 " + std::to_string(state.score) + " / " + std::to_string(state.target_score));
    time_label_->setString(format_time(state.remaining_seconds));
    time_label_->setTextColor(state.remaining_seconds < 30 ? Color4B(kCoral)
                                                           : Color4B(kCream));
    role_label_->setString(mode_ == PlayMode::Solo ? "单人主厨" : player_id_ == 0 ? "P1 房主（蓝色）" : "P2 伙伴（粉色）");
    if (bonus_label_ != nullptr) {
        const bool both_online = state.players.size() == 2 && state.players[0].connected &&
                                 state.players[1].connected;
        std::string badge;
        if (both_online) badge = "同舟共济 +20%";
        if (state.anniversary) badge = badge.empty() ? "校庆日 1907" : badge + " · 1907";
        if (badge.empty()) badge = BuildLevel(state.level_id).spring_season ? "樱花季限定" : "单人经营";
        bonus_label_->setString(badge);
        bonus_label_->setTextColor(Color4B(state.anniversary ? kCoral
                                         : both_online || BuildLevel(state.level_id).spring_season
                                               ? kSakuraDeep
                                               : kMuted));
    }
    UpdateOrders(state);
    const auto mine = std::find_if(state.players.begin(), state.players.end(),
                                   [this](const Player& player) { return player.id == player_id_; });
    held_label_->setString(mine == state.players.end() ? "等待恢复席位" : DescribeItem(
        mine->held_item.has_value() ? &*mine->held_item : nullptr));
    UpdateStations(state, mine == state.players.end() ? nullptr : &*mine);
    if (!state.event_log.empty() && notification_time_ <= 0) {
        std::string message = state.event_log.back();
        const std::string hostPrefix = "房主：";
        if (mode_ == PlayMode::Solo && message.compare(0, hostPrefix.size(), hostPrefix) == 0)
            message.erase(0, hostPrefix.size());
        event_label_->setString(message);
    }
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
    if (mode_ == PlayMode::Solo) {
        const int number = static_cast<int>(requested_level_);
        network_label_->setString((number < 10 ? "0" : "") + std::to_string(number) + "   " +
                                  BuildLevel(requested_level_).name);
    } else if (mode_ == PlayMode::Host) network_label_->setString("局域网房主\n" + local_ip_ + " : 47077");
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
    auto refreshLobby = [this] {
        std::string detail;
        for (const Player& player : snapshot_->players) {
            detail += player.name + (player.connected ? "（在线）" : "（离线）") +
                      (player.ready ? " 已准备\n" : " 未准备\n");
        }
        if (mode_ == PlayMode::Host) detail += "房主地址  " + local_ip_ + "    端口 47077";
        else detail += "等待双方准备，由房主开始";
        modal_detail_->setString(detail);
    };
    if (rendered_phase_ == phase) {
        if (phase == Phase::Lobby) refreshLobby();
        return;
    }
    if (modal_ != nullptr) modal_->removeFromParent();
    modal_ = Node::create();
    addChild(modal_, 20);
    modal_detail_ = nullptr;
    lobby_ready_ = nullptr;
    lobby_start_ = nullptr;
    ResetInput();
    rendered_phase_ = phase;
    UpdateChefs(0);
    if (phase == Phase::Playing) return;
    AddModalShield(modal_, Color4B(6, 20, 40, phase == Phase::Lobby ? 115 : 190));
    Panel(modal_, 292, 128, 696, 486, Rgba(kPaper));
    Panel(modal_, 292, 610, 696, 4, Rgba(kSakura));
    const KitchenLevel level = BuildLevel(snapshot_->level_id);
    if (phase == Phase::Lobby) {
        // The guest does not know the host's map until join_ok arrives, so the
        // lobby title must come from the authoritative snapshot, not the request.
        Text(modal_, std::string(snapshot_->anniversary ? "校庆日 · " : "") + level.name + " · 营业准备",
             640, 566, 33, kInk)->enableBold();
        Text(modal_, snapshot_->anniversary
                         ? "校庆日 1907：目标 +15% · 订单更快"
                         : level.spring_season ? "樱花季限定：青团与樱花糕上架"
                                               : "双人同舟共济：共同经手同一餐盘 +20%",
             640, 520, 16, kSakuraDeep);
        modal_detail_ = Text(modal_, "", 640, 462, 21, kInk);
        refreshLobby();
        lobby_ready_ = Button::Create("准备 / 取消准备", {380, 301}, {246, 67}, [this] {
            bool ready = false;
            if (snapshot_) {
                for (const Player& player : snapshot_->players) {
                    if (player.id == player_id_) ready = !player.ready;
                }
            }
            Send("ready", ready);
        }, kTeal);
        modal_->addChild(lobby_ready_, 25);
        if (mode_ != PlayMode::Guest) {
            lobby_start_ = Button::Create("开始营业", {666, 301}, {226, 67}, [this] { Send("start"); },
                                          kCoral);
            modal_->addChild(lobby_start_, 25);
        } else {
            Text(modal_, "等待房主开始营业", 776, 334, 21, kMuted);
        }
        Button* back = Button::Create("返回菜单", {515, 184}, {250, 55}, [this] { ReturnToMenu(); },
                                       kSlate);
        modal_->addChild(back, 25);
    } else if (phase == Phase::Paused) {
        Text(modal_, "营业已暂停", 640, 534, 40, kInk)->enableBold();
        Text(modal_, "关卡、订单及加工计时全部停止", 640, 473, 23, kMuted);
        Button* resume = Button::Create("继续营业", {373, 335}, {245, 68}, [this] { Send("pause", false); },
                                         kTeal);
        modal_->addChild(resume, 25);
        Button* restart = Button::Create("重新开始", {655, 335}, {245, 68}, [this] { Send("restart"); },
                                          kCoral);
        restart->setVisible(mode_ != PlayMode::Guest);
        modal_->addChild(restart, 25);
        Button* back = Button::Create("返回菜单", {515, 191}, {250, 56}, [this] { ReturnToMenu(); },
                                       kSlate);
        modal_->addChild(back, 25);
    } else {
        const bool won = snapshot_->won;
        const Color3B result_color = won ? kTeal : kCoral;
        const Color3B stamp_color = won ? kSakuraDeep : kSlate;
        Text(modal_, won ? "营业目标达成" : "营业结束 · 继续加油", 640, 529, 39, result_color)->enableBold();
        Text(modal_, "本局得分  " + std::to_string(snapshot_->score) + " / 目标 " +
             std::to_string(snapshot_->target_score), 640, 452, 28, kInk);
        std::string note;
        if (snapshot_->anniversary) note = "校庆日 1907 特别营业";
        if (mode_ != PlayMode::Solo) note = note.empty() ? "双人同舟共济营业" : note + " · 双人同舟共济";
        if (level.spring_season) note = note.empty() ? "樱花季限定菜单" : note + " · 樱花季限定";
        if (!note.empty()) Text(modal_, note, 640, 410, 17, kSakuraDeep);
        Text(modal_, "已完成一局，可以重新挑战或选择其他厨房", 640, 372, 20, kMuted);
        auto* stamp = Node::create();
        stamp->setPosition({892, 514});
        stamp->setRotation(-11);
        modal_->addChild(stamp, 22);
        auto* seal = DrawNode::create();
        seal->drawSolidCircle(Vec2::ZERO, 46, 0, 48, Rgba(won ? kSakura : kSlate, .12F));
        seal->drawCircle(Vec2::ZERO, 46, 0, 48, false, Rgba(stamp_color, .92F));
        seal->drawCircle(Vec2::ZERO, 39, 0, 48, false, Rgba(stamp_color, .55F));
        stamp->addChild(seal);
        Text(stamp, "同济", 0, 8, 20, stamp_color)->enableBold();
        Text(stamp, "1907", 0, -15, 14, stamp_color);
        Button* restart = Button::Create("再来一局", {373, 277}, {245, 68}, [this] { Send("restart"); },
                                          kTeal);
        restart->setVisible(mode_ != PlayMode::Guest);
        modal_->addChild(restart, 25);
        Button* back = Button::Create("返回菜单", {655, 277}, {245, 68}, [this] { ReturnToMenu(); },
                                       kCoral);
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
    if (!result.accepted) Notify(result.message);
    snapshot_ = room_->Snapshot();
    last_rendered_revision_ = snapshot_->revision;
    if (action == "interact" && result.accepted) notification_time_ = 0;
    if (action == "restart" && result.accepted && mode_ == PlayMode::Solo) {
        ResetInput();
        notification_time_ = 0;
        return Send("start");
    }
    RefreshView();
    return result;
}

void KitchenScene::SendMovement(const Vec2& direction, bool force) {
    if (!force && (direction - last_sent_direction_).lengthSquared() < 0.005F) return;
    // Only analog input needs throttling. Keyboard changes are already deduplicated.
    if (joystick_touch_id_ >= 0 && resend_timer_ > 0 && !force) return;
    resend_timer_ = 0.06F;
    last_sent_direction_ = direction;
    if (!snapshot_ || snapshot_->phase != Phase::Playing) return;
    if (mode_ == PlayMode::Guest && !connected_) return;
    Send("move", false, direction.x, direction.y);
}

void KitchenScene::Notify(const std::string& text) {
    if (event_label_ != nullptr && !text.empty() && text != "操作成功") {
        notification_time_ = 2.F;
        event_label_->setString(text);
    }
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
            SaveSetting("lan_reconnect_token", token_);
            SaveSetting("lan_last_host", host_address_);
            snapshot_ = SnapshotFromJson(value.at("state").at("snapshot"));
            // A fresh scene or a restarted app counts from 1 again, so continue
            // above the seat's last consumed sequence reported by the host.
            sequence_ = std::max(sequence_, value.value("last_sequence", uint64_t{0}) + 1);
            reconnect_seconds_ = 0.0F;
            reconnect_expired_ = false;
            last_rendered_revision_ = UINT64_MAX;
            Notify(UserDefault::getInstance() ? value.value("message", "已加入")
                                              : "已加入。本地设置不可写，退出程序后需重新加入");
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
                ResetInput();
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
    notification_time_ = std::max(0.F, notification_time_ - delta_seconds);
    UpdateChefs(delta_seconds);
    if (snapshot_ && snapshot_->phase == Phase::Playing && connected_) {
        using Key = EventKeyboard::KeyCode;
        const auto held = [this](Key a, Key b) { return keys_.count(a) || keys_.count(b) ? 1.F : 0.F; };
        Vec2 direction(held(Key::KEY_D, Key::KEY_RIGHT_ARROW) - held(Key::KEY_A, Key::KEY_LEFT_ARROW),
                       held(Key::KEY_W, Key::KEY_UP_ARROW) - held(Key::KEY_S, Key::KEY_DOWN_ARROW));
        if (direction.isZero()) direction = joystick_direction_;
        if (direction.lengthSquared() > 1) direction.normalize();
        SendMovement(direction, direction.isZero() && !last_sent_direction_.isZero());
    }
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
    ResetInput();
    SendMovement(Vec2::ZERO, true);
    if (mode_ != PlayMode::Guest && room_ != nullptr && snapshot_ && snapshot_->phase == Phase::Playing) {
        Send("pause", true);
        if (mode_ == PlayMode::Host) transport_.BroadcastSnapshots();
    }
}

void KitchenScene::ReturnToMenu() {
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
