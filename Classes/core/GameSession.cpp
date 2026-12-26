#include "GameSession.h"

#include <sstream>

namespace kitchen {

namespace {
// Level-specific deterministic rules live in the core, never in touch handling.

// "同舟共济": every hand that touches an ingredient or a plate leaves a mark,
// so a served dish knows whether both seats worked on it.
void MarkContributor(Item& item, int player_id) {
    if (player_id >= 0 && player_id < static_cast<int>(item.contributors.size())) {
        item.contributors[static_cast<size_t>(player_id)] = true;
    }
}

void MergeContributors(Item& target, const Item& source) {
    for (size_t i = 0; i < target.contributors.size(); ++i) {
        target.contributors[i] = target.contributors[i] || source.contributors[i];
    }
}

}  // namespace

ActionResult ActionResult::Ok(std::string message_value) {
    return {true, RejectCode::None, std::move(message_value)};
}

ActionResult ActionResult::Reject(RejectCode code_value, std::string message_value) {
    return {false, code_value, std::move(message_value)};
}

GameSession::GameSession(LevelId level_id, int player_count, bool anniversary)
    : level_(LevelForSession(level_id, anniversary)),
      player_count_(std::clamp(player_count, 1, 2)) {
    Reset();
}

void GameSession::Reset() {
    phase_ = Phase::Lobby;
    score_ = 0;
    // revision_ deliberately stays monotonic: a restart is a new state, not a
    // rollback to the old lobby revision, so peers never reject it as stale.
    remaining_seconds_ = level_.duration_seconds;
    next_recipe_index_ = 0;
    next_order_id_ = 1;
    winner_ = 0;
    stations_ = level_.stations;
    orders_.clear();
    event_log_.clear();
    players_.clear();
    for (int i = 0; i < player_count_; ++i) {
        Player player;
        player.id = i;
        player.name = i == 0 ? "房主" : "伙伴";
        player.position = level_.spawn_points.at(static_cast<size_t>(i));
        player.ready = player_count_ == 1;
        player.connected = player_count_ == 1 || i == 0;
        players_.push_back(std::move(player));
    }
    AddEvent("已恢复关卡初始状态");
    ++revision_;
}

ActionResult GameSession::SetReady(int player_id, bool ready) {
    if (phase_ != Phase::Lobby) {
        return ActionResult::Reject(RejectCode::WrongPhase, "本局已开始，不能更改准备状态");
    }
    if (player_id < 0 || player_id >= static_cast<int>(players_.size())) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家席位不存在");
    }
    players_[static_cast<size_t>(player_id)].ready = ready;
    ++revision_;
    return ActionResult::Ok(ready ? "已准备" : "已取消准备");
}

ActionResult GameSession::StartGame(int requesting_player_id) {
    if (requesting_player_id != 0) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "只有房主可以开始关卡");
    }
    if (phase_ != Phase::Lobby) {
        return ActionResult::Reject(RejectCode::WrongPhase, "当前状态不能开始游戏");
    }
    const bool everyone_ready = std::all_of(
        players_.begin(), players_.end(), [](const Player& player) { return player.ready; });
    if (!everyone_ready) {
        return ActionResult::Reject(RejectCode::NotReady, "等待所有玩家准备");
    }
    if (player_count_ == 2 && !players_[1].connected) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "等待第二位玩家连接");
    }
    phase_ = Phase::Playing;
    SpawnInitialOrders();
    if (level_.anniversary) {
        // Event lines are shown in a 210 px side panel; break them at phrase
        // boundaries so the wrap never splits a word.
        AddEvent("校庆日 1907 特别营业\n订单更快 · 目标更高");
    } else if (level_.spring_season) {
        AddEvent("樱花季限定营业\n青团与樱花糕上架");
    } else {
        AddEvent("关卡开始\n注意订单剩余时间");
    }
    ++revision_;
    return ActionResult::Ok("关卡开始");
}

ActionResult GameSession::SetPaused(int requesting_player_id, bool paused) {
    if (requesting_player_id < 0 || requesting_player_id >= player_count_) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家席位不存在");
    }
    if (paused && phase_ != Phase::Playing) {
        return ActionResult::Reject(RejectCode::WrongPhase, "当前不在进行中的关卡");
    }
    if (!paused && phase_ != Phase::Paused) {
        return ActionResult::Reject(RejectCode::WrongPhase, "当前没有可继续的暂停");
    }
    phase_ = paused ? Phase::Paused : Phase::Playing;
    for (Player& player : players_) {
        player.direction = {};
    }
    AddEvent(paused ? "已暂停\n订单倒计时与加工暂停" : "继续营业");
    ++revision_;
    return ActionResult::Ok(paused ? "已暂停" : "已继续");
}

ActionResult GameSession::SetDirection(int player_id, float x, float y) {
    if (phase_ != Phase::Playing) {
        return ActionResult::Reject(RejectCode::WrongPhase, "暂停或结算时不能移动");
    }
    if (player_id < 0 || player_id >= player_count_) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家席位不存在");
    }
    players_[static_cast<size_t>(player_id)].direction = ClampDirection(x, y);
    return ActionResult::Ok();
}

void GameSession::SetConnected(int player_id, bool connected) {
    if (player_id < 0 || player_id >= player_count_) {
        return;
    }
    Player& player = players_[static_cast<size_t>(player_id)];
    player.connected = connected;
    player.direction = {};
    ++revision_;
}

ActionResult GameSession::Interact(int player_id) {
    if (phase_ != Phase::Playing) {
        return ActionResult::Reject(RejectCode::WrongPhase, "请先开始或继续关卡");
    }
    if (player_id < 0 || player_id >= player_count_) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家席位不存在");
    }
    Player& player = players_[static_cast<size_t>(player_id)];
    if (!player.connected) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家已断线，请重新连接");
    }
    size_t nearest_index = stations_.size();
    float nearest_distance = std::numeric_limits<float>::max();
    for (size_t i = 0; i < stations_.size(); ++i) {
        const Station& station = stations_[i];
        const float distance = DistanceSquared(player.position, station.center);
        if (distance <= nearest_distance && CanInteract(player, station)) {
            nearest_distance = distance;
            nearest_index = i;
        }
    }
    if (nearest_index == stations_.size()) {
        return ActionResult::Reject(RejectCode::OutOfRange, "靠近一个工位再操作");
    }
    Station& nearest = stations_[nearest_index];
    ActionResult result = ActionResult::Reject(RejectCode::InvalidStation, "该工位不可操作");
    if (IsSourceStation(nearest.type)) {
        result = HandleIngredientSource(player, nearest);
    } else if (IsProcessorStation(nearest.type)) {
        result = HandleProcessor(player, nearest);
    } else {
        switch (nearest.type) {
            case StationType::PlateSource:
                result = HandlePlateSource(player);
                break;
            case StationType::Trash:
                result = HandleTrash(player);
                break;
            case StationType::Assembly:
                result = HandleAssembly(player, nearest);
                break;
            case StationType::Serving:
                result = HandleServing(player);
                break;
            default:
                break;
        }
    }
    if (result.accepted) {
        ++revision_;
        AddEvent(player.name + "：" + result.message);
    }
    return result;
}

void GameSession::Tick(float delta_seconds) {
    if (phase_ != Phase::Playing || !std::isfinite(delta_seconds) || delta_seconds <= 0.0F) {
        return;
    }
    for (Player& player : players_) {
        if (!player.connected) {
            continue;
        }
        // Axis-separated movement prevents tunnelling through corners at fixed steps.
        const Vec2 horizontal{player.position.x + player.direction.x * kPlayerSpeed * delta_seconds,
                              player.position.y};
        if (IsWalkable(horizontal)) {
            player.position.x = horizontal.x;
        }
        const Vec2 vertical{player.position.x,
                            player.position.y + player.direction.y * kPlayerSpeed * delta_seconds};
        if (IsWalkable(vertical)) {
            player.position.y = vertical.y;
        }
    }
    for (Station& station : stations_) {
        AdvanceStation(station, delta_seconds);
    }
    std::vector<uint64_t> expired;
    for (Order& order : orders_) {
        order.remaining_seconds = std::max(0.0F, order.remaining_seconds - delta_seconds);
        if (order.remaining_seconds <= 0.0F) {
            expired.push_back(order.id);
        }
    }
    for (uint64_t id : expired) {
        auto found = std::find_if(orders_.begin(), orders_.end(),
                                  [id](const Order& order) { return order.id == id; });
        if (found != orders_.end()) {
            AddEvent("订单 #" + std::to_string(id) + " 已超时\n不能得分");
            orders_.erase(found);
        }
        SpawnInitialOrders();
    }
    remaining_seconds_ = std::max(0.0F, remaining_seconds_ - delta_seconds);
    ++revision_;
    if (remaining_seconds_ <= 0.0F) {
        phase_ = Phase::Finished;
        for (Player& player : players_) {
            player.direction = {};
        }
        winner_ = won() ? 1 : -1;
        AddEvent(won() ? "时间到\n营业目标达成！" : "时间到\n未达到营业目标");
    }
}

bool GameSession::IsWalkable(const Vec2& position) const {
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        position.x < kPlayerRadius || position.y < kPlayerRadius ||
        position.x > level_.world_size.x - kPlayerRadius ||
        position.y > level_.world_size.y - kPlayerRadius) {
        return false;
    }
    auto overlaps = [&position](const Vec2& center, const Vec2& half_size) {
        return std::abs(position.x - center.x) < half_size.x + kPlayerRadius &&
               std::abs(position.y - center.y) < half_size.y + kPlayerRadius;
    };
    for (const Rect& wall : level_.walls) {
        if (overlaps(wall.center, wall.half_size)) {
            return false;
        }
    }
    for (const Station& station : stations_) {
        if (overlaps(station.center, station.half_size)) {
            return false;
        }
    }
    return true;
}

bool GameSession::CanInteract(const Player& player, const Station& station) const {
    const float dx = std::max(std::abs(player.position.x - station.center.x) - station.half_size.x,
                              0.0F);
    const float dy = std::max(std::abs(player.position.y - station.center.y) - station.half_size.y,
                              0.0F);
    return dx * dx + dy * dy <= (kInteractRange - 24.0F) * (kInteractRange - 24.0F);
}

ActionResult GameSession::HandleIngredientSource(Player& player, Station& station) {
    if (player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsFull, "手上已有物品，先放下或丢弃");
    }
    const Ingredient ingredient = SourceIngredient(station.type);
    Item food = Item::Food(ingredient);
    MarkContributor(food, player.id);
    player.held_item = std::move(food);
    return ActionResult::Ok("取出" + IngredientName(ingredient));
}

ActionResult GameSession::HandlePlateSource(Player& player) {
    if (player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsFull, "同一时间只能持有一件物品");
    }
    Item plate = Item::Plate();
    MarkContributor(plate, player.id);
    player.held_item = std::move(plate);
    return ActionResult::Ok("取出一个空餐盘");
}

ActionResult GameSession::HandleTrash(Player& player) {
    if (!player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, "手上没有可清理的物品");
    }
    player.held_item.reset();
    return ActionResult::Ok("已清理物品（含烧焦菜品）");
}

ActionResult GameSession::HandleProcessor(Player& player, Station& station) {
    const bool prep = IsPrepStation(station.type);
    const bool marinate = station.type == StationType::Marinate;
    const std::string action = StationActionName(station.type);
    if (station.item.has_value()) {
        if (player.held_item.has_value()) {
            return ActionResult::Reject(RejectCode::StationOccupied, "工位被占用，先取走上面的物品");
        }
        player.held_item = station.item;
        station.item.reset();
        station.elapsed = 0.0F;
        MarkContributor(*player.held_item, player.id);
        return ActionResult::Ok("取走" + StationName(station.type) + "上的物品");
    }
    if (!player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty,
                                    prep ? "先取一份食材再" + action : "先取食材再" + action);
    }
    Item food = *player.held_item;
    if (food.kind != ItemKind::Food) {
        return ActionResult::Reject(RejectCode::NeedsFood, "此工位只能处理食材，餐盘请去装盘台");
    }
    if (food.IsBurnt()) {
        return ActionResult::Reject(RejectCode::NotReady, "食材已烧焦，请送到回收桶清理");
    }
    if (prep) {
        if (food.chopped) {
            return ActionResult::Reject(RejectCode::NotReady, "食材已完成" + action);
        }
        if (food.heat != HeatState::Raw) {
            return ActionResult::Reject(RejectCode::NotReady, "已加热的食材不能再" + action);
        }
        if (marinate) {
            if (food.ingredient != Ingredient::PorkChop) {
                return ActionResult::Reject(RejectCode::NotReady, "腌制台专用于猪排腌制");
            }
        } else {
            if (food.ingredient == Ingredient::PorkChop) {
                return ActionResult::Reject(RejectCode::NotReady, "猪排请到腌制台腌制");
            }
            if (!IngredientNeedsPrep(food.ingredient)) {
                return ActionResult::Reject(RejectCode::NotReady,
                                            IngredientName(food.ingredient) + "无需切配，可直接加工");
            }
        }
    } else {
        if (food.heat == HeatState::Cooked) {
            return ActionResult::Reject(RejectCode::NotReady, "食材已熟，及时装到餐盘里");
        }
        if (station.type == StationType::SoyMilkMachine) {
            if (food.ingredient != Ingredient::Soybean) {
                return ActionResult::Reject(RejectCode::NotReady, "豆浆机只处理黄豆");
            }
        } else if (station.type == StationType::NoodlePot) {
            if (food.ingredient != Ingredient::Noodles) {
                return ActionResult::Reject(RejectCode::NotReady, "煮面炉只煮面条");
            }
        } else if (station.type == StationType::Steamer) {
            // The steamer accepts raw food directly (rice, qingtuan, sakura
            // cake) and prepped food (xiaolongbao dough and filling).
        } else if (!food.chopped) {
            return ActionResult::Reject(RejectCode::NotReady,
                                        "先在切配台或腌制台预处理，再" + action);
        }
    }
    MarkContributor(food, player.id);
    station.item = std::move(food);
    station.elapsed = 0.0F;
    player.held_item.reset();
    return ActionResult::Ok("开始" + action + (prep ? "，进度满后取走" : "，注意及时取出"));
}

ActionResult GameSession::HandleAssembly(Player& player, Station& station) {
    if (!player.held_item.has_value() && !station.item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, "先拿餐盘或处理好的食材");
    }
    if (!player.held_item.has_value()) {
        player.held_item = station.item;
        station.item.reset();
        MarkContributor(*player.held_item, player.id);
        return ActionResult::Ok("取走装盘台上的物品");
    }
    if (!station.item.has_value()) {
        MarkContributor(*player.held_item, player.id);
        station.item = player.held_item;
        player.held_item.reset();
        return ActionResult::Ok("物品已放到装盘台");
    }
    Item& plate = player.held_item->kind == ItemKind::Plate ? *player.held_item : *station.item;
    Item& food = player.held_item->kind == ItemKind::Food ? *player.held_item : *station.item;
    if (plate.kind != ItemKind::Plate || food.kind != ItemKind::Food) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "只支持把食材合并到一个餐盘");
    }
    // Chopped raw food is valid for cold dishes (学苑沙拉, 葱油); cooked food
    // without chopping is valid for steamed rice. The recipe match at serving
    // decides whether the exact preparation was correct.
    if ((!food.chopped && food.heat != HeatState::Cooked) || food.IsBurnt()) {
        return ActionResult::Reject(RejectCode::NotReady,
                                    "只能把处理过且未焦的食材装盘（是否加热按菜谱）");
    }
    if (plate.foods.size() >= 4) {
        return ActionResult::Reject(RejectCode::StationOccupied, "餐盘已满，请核对菜谱");
    }
    MergeContributors(plate, food);
    MarkContributor(plate, player.id);
    plate.foods.push_back(food);
    if (player.held_item->kind == ItemKind::Food) {
        player.held_item = plate;
        station.item.reset();
    } else {
        station.item.reset();
    }
    return ActionResult::Ok("已合并食材：" + RecipeBook::PlateDescription(plate));
}

ActionResult GameSession::HandleServing(Player& player) {
    if (!player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, "先把完成的菜品放到餐盘再交付");
    }
    if (player.held_item->kind != ItemKind::Plate || player.held_item->foods.empty()) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "出餐口只接受装有完成菜品的餐盘");
    }
    if (player.held_item->IsBurnt()) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "烧焦菜品不可交付，请去回收桶清理");
    }
    const Order* match = nullptr;
    for (const Order& order : orders_) {
        if (order.remaining_seconds <= 0.0F || !RecipeBook::Matches(*player.held_item, order.recipe)) {
            continue;
        }
        // Deterministic ambiguous-order rule: nearest deadline, then creation ID.
        if (match == nullptr || order.remaining_seconds < match->remaining_seconds ||
            (order.remaining_seconds == match->remaining_seconds && order.id < match->id)) {
            match = &order;
        }
    }
    if (match == nullptr) {
        return ActionResult::Reject(RejectCode::OrderUnavailable,
                                    "错单：没有匹配的未超时订单，餐盘仍在你手中");
    }
    const uint64_t order_id = match->id;
    const int base_points = RecipeBook::Get(match->recipe).points;
    Item& delivered = *player.held_item;
    MarkContributor(delivered, player.id);
    const bool both_seats = player_count_ == 2 && players_.size() == 2 &&
                            delivered.contributors[0] && delivered.contributors[1];
    // A disconnected partner can no longer share the credit: only connected
    // seats count toward the co-op bonus.
    const bool coop_bonus = both_seats && players_[0].connected && players_[1].connected;
    const int points = coop_bonus ? base_points * (100 + kCoopBonusPercent) / 100 : base_points;
    const std::string bonus_note = coop_bonus ? "（同舟共济 +20%）" : "";
    orders_.erase(std::find_if(orders_.begin(), orders_.end(),
                               [order_id](const Order& order) { return order.id == order_id; }));
    score_ += points;
    player.held_item.reset();
    SpawnInitialOrders();
    std::string event = "正确交付订单 #" + std::to_string(order_id) + "\n+" +
                        std::to_string(points) + " 分";
    if (coop_bonus) event += "\n同舟共济 +20%";
    AddEvent(event);
    return ActionResult::Ok("交付成功，+" + std::to_string(points) + " 分" + bonus_note);
}

void GameSession::AdvanceStation(Station& station, float delta_seconds) {
    if (!station.item.has_value() || station.item->kind != ItemKind::Food) {
        return;
    }
    Item& food = *station.item;
    if (food.IsBurnt()) {
        return;
    }
    const float duration = ProcessorSeconds(station.type);
    if (IsPrepStation(station.type)) {
        if (food.chopped) {
            return;
        }
        station.elapsed = std::min(duration, station.elapsed + delta_seconds);
        if (station.elapsed >= duration) {
            food.chopped = true;
            AddEvent(StationActionName(station.type) + "完成：" + IngredientName(food.ingredient));
        }
        return;
    }
    if (!IsHeatedStation(station.type)) {
        return;
    }
    if (food.heat == HeatState::Raw) {
        station.elapsed = std::min(duration, station.elapsed + delta_seconds);
        if (station.elapsed >= duration) {
            food.heat = HeatState::Cooked;
            // The burn countdown starts once the dish is ready, so slower
            // stations (braiser 6 s, steamer 5 s) keep the same 8 s window.
            station.elapsed = 0.0F;
            AddEvent(StationActionName(station.type) + "完成，请尽快取出\n" +
                     IngredientName(food.ingredient));
        }
    } else if (food.heat == HeatState::Cooked) {
        station.elapsed = std::min(kBurnSeconds, station.elapsed + delta_seconds);
        if (station.elapsed >= kBurnSeconds) {
            food.heat = HeatState::Burnt;
            AddEvent("食物烧焦了！\n请清理" + StationName(station.type));
        }
    }
}

void GameSession::AddEvent(std::string event) {
    event_log_.push_back(std::move(event));
    if (event_log_.size() > 40) {
        event_log_.erase(event_log_.begin());
    }
}

void GameSession::SpawnInitialOrders() {
    if (level_.order_sequence.empty()) {
        return;
    }
    // The preset sequence is cycled so a long level never runs out of orders.
    // max_orders also gives each map a demonstrably different order combination.
    const size_t capacity = static_cast<size_t>(std::clamp(level_.max_orders, 2, 4));
    while (orders_.size() < capacity) {
        const RecipeId id = level_.order_sequence[next_recipe_index_ % level_.order_sequence.size()];
        ++next_recipe_index_;
        const Recipe& recipe = RecipeBook::Get(id);
        float seconds = level_.order_seconds;
        if (recipe.order_seconds > 0.0F) {
            seconds = std::min(seconds, recipe.order_seconds);
        }
        orders_.push_back(Order{next_order_id_++, id, seconds, seconds, {{false, false}}});
    }
}

}  // namespace kitchen
