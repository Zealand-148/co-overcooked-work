#include "GameSession.h"

namespace kitchen {
namespace {

void Face(Player& player, Vec2 input) {
    if (std::abs(input.x) > std::abs(input.y)) {
        player.facing = input.x > 0 ? Facing::Right : Facing::Left;
    } else if (input.y != 0) {
        player.facing = input.y > 0 ? Facing::Up : Facing::Down;
    }
}

void Stop(Player& player) {
    player.direction = {};
    player.sprint_requested = false;
}

}  // namespace

ActionResult ActionResult::Ok(std::string message_value) {
    return {true, RejectCode::None, std::move(message_value)};
}

ActionResult ActionResult::Reject(RejectCode code_value, std::string message_value) {
    return {false, code_value, std::move(message_value)};
}

// 构造时只生成一次地图。明确限制席位数，保证每个玩家都有合法出生点。
GameSession::GameSession(LevelId level_id, int player_count)
    : level_(BuildLevel(level_id)), player_count_(std::clamp(player_count, 1, 2)) {
    Reset();
}

void GameSession::Reset() {
    phase_ = Phase::Lobby;
    score_ = 0;
    mission_completed_ = false;
    // 重开也是新状态。保留原版本号并在末尾递增，避免客户端把新大厅当成过期快照。
    remaining_seconds_ = level_.duration_seconds;
    next_recipe_index_ = 0;
    next_order_id_ = 1;
    stations_ = level_.stations;  // 值拷贝恢复空工位，清除上局食材和加工进度。
    orders_.clear();
    event_log_.clear();
    players_.clear();
    for (int i = 0; i < player_count_; ++i) {
        Player player;
        player.id = i;
        player.name = i == 0 ? "房主" : "伙伴";
        player.position = level_.spawn_points.at(static_cast<size_t>(i));
        // 单人自动准备。双人只预留客席，连接和准备是两个独立条件。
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
    // 不依赖按钮是否可见，权威会话始终检查开局条件。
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
    AddEvent(level_.mission_name + "  ·  “" + level_.mission_note + "”");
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
    // 暂停时触摸可能已被抬起或取消。双向切换均清空方向，避免恢复后继续滑行。
    phase_ = paused ? Phase::Paused : Phase::Playing;
    for (Player& player : players_) {
        Stop(player);
    }
    AddEvent(paused ? "关卡、订单和加工已暂停" : "继续营业");
    ++revision_;
    return ActionResult::Ok(paused ? "已暂停" : "已继续");
}

ActionResult GameSession::SetDirection(int player_id, float x, float y, bool sprint) {
    if (phase_ != Phase::Playing) {
        return ActionResult::Reject(RejectCode::WrongPhase, "暂停或结算时不能移动");
    }
    if (player_id < 0 || player_id >= player_count_) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家席位不存在");
    }
    Player& player = players_[static_cast<size_t>(player_id)];
    if (!player.connected) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家已断线，请重新连接");
    }
    // 此处仅记录方向。位置由 Tick 统一推进，摇杆事件频率不会改变移动速度。
    player.direction = ClampDirection(x, y);
    player.sprint_requested = sprint;
    Face(player, player.direction);
    return ActionResult::Ok();
}

void GameSession::SetConnected(int player_id, bool connected) {
    if (player_id < 0 || player_id >= player_count_) {
        return;
    }
    Player& player = players_[static_cast<size_t>(player_id)];
    // 断线保留持有物和位置，恢复连接时也必须重新输入方向。
    player.connected = connected;
    Stop(player);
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
    // 与界面高亮使用同一距离算法。即使快照滞后，也只以此刻权威位置决定目标。
    const Station* target = NearestStation(player, stations_);
    if (!target) {
        return ActionResult::Reject(RejectCode::OutOfRange, "靠近一个工位再操作");
    }
    // target 指向 stations_ 的元素。由地址差取回下标，让修改权留在会话内部。
    Station& nearest = stations_[static_cast<size_t>(target - stations_.data())];
    ActionResult result = ActionResult::Reject(RejectCode::InvalidStation, "该工位不可操作");
    switch (nearest.type) {
        case StationType::PorkChopSource:
        case StationType::GreensSource:
        case StationType::DoughSource:
            result = HandleIngredientSource(player, nearest);
            break;
        case StationType::PlateSource:
            result = HandlePlateSource(player);
            break;
        case StationType::Trash:
            result = HandleTrash(player);
            break;
        case StationType::CuttingBoard:
        case StationType::Stove:
            result = HandleProcessor(player, nearest);
            break;
        case StationType::Staging:
            if (nearest.item && player.held_item) {
                player.held_item.swap(nearest.item);
                result = ActionResult::Ok("已与备料台交换物品");
            } else if (nearest.item || player.held_item) {
                player.held_item.swap(nearest.item);
                result = ActionResult::Ok(player.held_item ? "从备料台取回物品" : "已暂存，可让搭档取走");
            } else {
                result = ActionResult::Reject(RejectCode::HandsEmpty, "备料台空着，可以放食材或餐盘");
            }
            break;
        case StationType::Assembly:
            result = HandleAssembly(player, nearest);
            break;
        case StationType::Serving:
            result = HandleServing(player);
            break;
    }
    // 失败原因直接回给发起者，成功才写入全员可见的事件日志并更新快照版本。
    if (result.accepted) {
        Face(player, {nearest.center.x - player.position.x, nearest.center.y - player.position.y});
        ++revision_;
        AddEvent(player.name + "：" + result.message);
    }
    return result;
}

void GameSession::Tick(float delta_seconds) {
    // 同一个闸门冻结移动、加工、订单和关卡计时，暂停时不会漏掉某个计时器。
    if (phase_ != Phase::Playing || !std::isfinite(delta_seconds) || delta_seconds <= 0.0F) {
        return;
    }
    for (Player& player : players_) {
        if (!player.connected) {
            continue;
        }
        // 固定小步长下先试 X 再试 Y。一个方向被挡住时，另一个方向仍能沿墙滑动。
        // 体力按实际跑动时间结算。耗尽后恢复到半管才允许再次冲刺。
        const float boost = player.sprint_requested && !player.exhausted
            ? std::min(delta_seconds, player.stamina) : 0.f;
        const Vec2 offset = player.direction * (kPlayerSpeed * (delta_seconds + boost * (kSprintMultiplier - 1)));
        const Vec2 before = player.position;
        const Vec2 horizontal = player.position + Vec2{offset.x, 0.0F};
        if (IsWalkable(horizontal)) {
            player.position.x = horizontal.x;
        }
        const Vec2 vertical = player.position + Vec2{0.0F, offset.y};
        if (IsWalkable(vertical)) {
            player.position.y = vertical.y;
        }
        if (DistanceSquared(player.position, before) > 0.0001F) {
            Face(player, player.direction);
            player.stamina -= boost;
            if (player.stamina <= 0) player.exhausted = true;
        } else if (boost > 0) {
            continue;  // 按住冲刺顶墙不额外消耗。
        }
        if (boost == 0) {
            player.stamina = std::min(kStaminaSeconds, player.stamina + .65F * delta_seconds);
            if (player.stamina >= .5F * kStaminaSeconds) player.exhausted = false;
        }
    }
    for (Station& station : stations_) {
        AdvanceStation(station, delta_seconds);
    }
    // erase 返回下一个有效迭代器。先遍历完原订单再批量补单，新增订单不会在本帧被扣时。
    for (auto it = orders_.begin(); it != orders_.end();) {
        it->remaining_seconds -= delta_seconds;
        if (it->remaining_seconds <= 0.0F) {
            AddEvent("订单 #" + std::to_string(it->id) + " 已超时，不能得分");
            it = orders_.erase(it);
        } else {
            ++it;
        }
    }
    SpawnInitialOrders();
    remaining_seconds_ = std::max(0.0F, remaining_seconds_ - delta_seconds);
    ++revision_;
    if (remaining_seconds_ <= 0.0F) {
        phase_ = Phase::Finished;
        for (Player& player : players_) {
            Stop(player);
        }
        AddEvent(won() ? "时间到，营业目标达成！" : "时间到，未达到营业目标");
    }
}

bool GameSession::IsWalkable(const Vec2& position) const {
    // 工位的占用会变化，几何位置在整局中固定。与点选寻路共用关卡的碰撞定义。
    return kitchen::IsWalkable(level_, position);
}

// 取料台无限供应，不占用台面，因此只需读取工位类型。
ActionResult GameSession::HandleIngredientSource(Player& player, const Station& station) {
    Ingredient ingredient = Ingredient::PorkChop;
    if (station.type == StationType::GreensSource) {
        ingredient = Ingredient::Greens;
    } else if (station.type == StationType::DoughSource) {
        ingredient = Ingredient::Dough;
    }
    if (player.held_item) {
        const auto& item = *player.held_item;
        if (item.kind != ItemKind::Food || item.ingredient != ingredient || item.chopped ||
            item.heat != HeatState::Raw) {
            return ActionResult::Reject(RejectCode::HandsFull, "只收本箱的原料，其他物品可放在备料台");
        }
        player.held_item.reset();
        return ActionResult::Ok("已放回" + StationName(station.type));
    }
    player.held_item = Item::Food(ingredient);
    return ActionResult::Ok("取出" + IngredientName(ingredient));
}

ActionResult GameSession::HandlePlateSource(Player& player) {
    if (player.held_item.has_value()) {
        if (player.held_item->kind == ItemKind::Plate && player.held_item->foods.empty()) {
            player.held_item.reset();
            return ActionResult::Ok("空餐盘已归还");
        }
        return ActionResult::Reject(RejectCode::HandsFull, "只可归还空餐盘，先去备料台放下手中物品");
    }
    player.held_item = Item::Plate();
    return ActionResult::Ok("取出一个空餐盘");
}

ActionResult GameSession::HandleTrash(Player& player) {
    if (!player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, "手上没有可清理的物品");
    }
    player.held_item.reset();
    return ActionResult::Ok("已清空手中物品");
}

ActionResult GameSession::HandleProcessor(Player& player, Station& station) {
    const bool is_cutting = station.type == StationType::CuttingBoard;
    if (station.item.has_value()) {
        if (player.held_item.has_value()) {
            if (!is_cutting && player.held_item->kind == ItemKind::Plate &&
                station.item->heat == HeatState::Cooked) {
                auto result = HandleAssembly(player, station);
                if (result.accepted) station.elapsed = 0.f;
                return result;
            }
            return ActionResult::Reject(RejectCode::StationOccupied, "工位已占用，可换一台或先放到备料台");
        }
        // 连点时第二次交互可能立即到达。保留加工进度，完工或烧焦后才允许取走。
        if (station.IsProcessing()) {
            return ActionResult::Reject(RejectCode::NotReady,
                                        is_cutting ? "切配中，请稍候" : "加热中，请稍候");
        }
        player.held_item.swap(station.item);
        station.elapsed = 0.0F;
        return ActionResult::Ok(player.held_item->IsBurnt() ? "取出焦菜，请送到回收桶" : "取走加工好的食材");
    }
    if (!player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, is_cutting ? "先取一份食材再切配" : "先取食材再加热");
    }
    // 先只读校验，所有前置条件通过后再交换槽位，失败时不会吞掉物品。
    const Item& food = *player.held_item;
    if (food.kind != ItemKind::Food) {
        return ActionResult::Reject(RejectCode::NeedsFood, "此工位只能处理食材，餐盘请去装盘台");
    }
    if (food.IsBurnt()) {
        return ActionResult::Reject(RejectCode::NotReady, "食材已烧焦，请送到回收桶清理");
    }
    if (is_cutting) {
        if (food.chopped) {
            return ActionResult::Reject(RejectCode::NotReady, "食材已完成切配");
        }
    } else {
        if (!food.chopped) {
            return ActionResult::Reject(RejectCode::NotReady, "先在切配台切配，再加热");
        }
        if (food.heat == HeatState::Cooked) {
            return ActionResult::Reject(RejectCode::NotReady, "食材已熟，及时装到餐盘里");
        }
    }
    station.item.swap(player.held_item);
    station.elapsed = 0.0F;
    return ActionResult::Ok(is_cutting ? "开始切配，进度满后取走" : "开始加热，注意及时取出");
}

ActionResult GameSession::HandleAssembly(Player& player, Station& station) {
    if (!player.held_item.has_value() && !station.item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, "先拿餐盘或处理好的食材");
    }
    // 恰好一个槽位为空时，用同一操作完成“取走”和“放下”。
    if (!player.held_item || !station.item) {
        player.held_item.swap(station.item);
        return ActionResult::Ok(player.held_item ? "取走装盘台上的物品" : "物品已放到装盘台");
    }
    // 允许先放餐盘或先放食材。先按角色区分对象，再用同一套条件校验。
    const bool holding_food = player.held_item->kind == ItemKind::Food;
    Item& plate = holding_food ? *station.item : *player.held_item;
    const Item& food = holding_food ? *player.held_item : *station.item;
    if (plate.kind != ItemKind::Plate || food.kind != ItemKind::Food) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "只支持把食材合并到一个餐盘");
    }
    if (!food.chopped || food.heat != HeatState::Cooked || food.IsBurnt()) {
        return ActionResult::Reject(RejectCode::NotReady, "只能把已切配、已加热且未焦的食材装盘");
    }
    if (plate.foods.size() >= kPlateCapacity) {
        return ActionResult::Reject(RejectCode::StationOccupied, "餐盘已满，请核对菜谱");
    }
    // 不让重复食材或不兼容的拼盘锁死成品。与实时订单无关，允许提前备菜。
    if (!plate.foods.empty()) {
        Item candidate = plate;
        candidate.foods.push_back(food);
        const auto& menu = RecipeBook::All();
        if (std::none_of(menu.begin(), menu.end(), [&](const Recipe& r) {
                return RecipeBook::Matches(candidate, r.id);
            })) {
            return ActionResult::Reject(RejectCode::WrongRecipe, "这两份不能拼盘，请另取空盘或暂存");
        }
    }
    plate.foods.push_back(food);
    if (holding_food) {
        player.held_item = std::move(station.item);
    }
    station.item.reset();
    // reset 会销毁台面对象，原先的 plate 引用可能已经失效。成品此时一定在手中。
    return ActionResult::Ok("已合并食材：" + RecipeBook::PlateDescription(*player.held_item));
}

ActionResult GameSession::HandleServing(Player& player) {
    if (!player.held_item.has_value()) {
        return ActionResult::Reject(RejectCode::HandsEmpty, "先把完成的菜品放到餐盘再交付");
    }
    // 先识别手中的焦菜，即使它没有装盘，也应提示直接清理。
    if (player.held_item->IsBurnt()) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "烧焦菜品不可交付，请去回收桶清理");
    }
    if (player.held_item->kind != ItemKind::Plate || player.held_item->foods.empty()) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "出餐口只接受装有完成菜品的餐盘");
    }
    auto match = orders_.end();
    for (auto it = orders_.begin(); it != orders_.end(); ++it) {
        if (it->remaining_seconds <= 0.0F || !RecipeBook::Matches(*player.held_item, it->recipe)) {
            continue;
        }
        // 同菜多单优先救最紧急的一单，时间相等时按编号选先生成的订单。
        if (match == orders_.end() || it->remaining_seconds < match->remaining_seconds ||
            (it->remaining_seconds == match->remaining_seconds && it->id < match->id)) {
            match = it;
        }
    }
    if (match == orders_.end()) {
        return ActionResult::Reject(RejectCode::OrderUnavailable,
                                    "错单：没有匹配的未超时订单，餐盘仍在你手中");
    }
    // erase 使被删除的迭代器失效。先保留日志和判分所需的值，再结算一次。
    const uint64_t order_id = match->id;
    const int points = RecipeBook::Get(match->recipe).points;
    const bool first_mission = !mission_completed_ && match->recipe == level_.mission_recipe;
    orders_.erase(match);
    score_ += points;
    std::string message = "交付订单 #" + std::to_string(order_id) + "，+" + std::to_string(points) + " 分";
    // 仅在有效订单结算后发奖。标记归会话所有，双人合作中另一位玩家也无法重复领取。
    if (first_mission) {
        mission_completed_ = true;
        score_ += kMissionBonus;
        message += " · " + level_.mission_name + " +" + std::to_string(kMissionBonus) + " 分";
    }
    player.held_item.reset();
    SpawnInitialOrders();
    // Interact 统一把反馈写进事件日志，避免每次交单产生两条提示。
    return ActionResult::Ok(std::move(message));
}

void GameSession::AdvanceStation(Station& station, float delta_seconds) {
    if (!station.item.has_value() || station.item->kind != ItemKind::Food) {
        return;
    }
    // 30 Hz 的浮点步长累加到 4 秒时可能略小于 4，避免进度显示已满但取不出来。
    constexpr float kTimeTolerance = 0.00001F;
    if (station.type == StationType::CuttingBoard && !station.item->chopped) {
        station.elapsed += delta_seconds;
        if (station.elapsed + kTimeTolerance >= kCutSeconds) {
            station.elapsed = kCutSeconds;
            station.item->chopped = true;
            AddEvent("切配完成：" + IngredientName(station.item->ingredient));
        }
    } else if (station.type == StationType::Stove && station.item->heat != HeatState::Burnt) {
        // 同一只钟先后触发熟、焦。一次推进若跨过两个阈值，直接落在最终状态。
        station.elapsed += delta_seconds;
        if (station.elapsed + kTimeTolerance >= kBurnSeconds) {
            station.elapsed = kBurnSeconds;
            station.item->heat = HeatState::Burnt;
            AddEvent("食物烧焦了！请清理炉灶");
        } else if (station.item->heat == HeatState::Raw && station.elapsed + kTimeTolerance >= kCookSeconds) {
            station.elapsed = std::max(kCookSeconds, station.elapsed);
            station.item->heat = HeatState::Cooked;
            AddEvent("加热完成，请尽快取出：" + IngredientName(station.item->ingredient));
        }
    }
}

void GameSession::AddEvent(std::string event) {
    event_log_.push_back(std::move(event));
    // 事件会随快照广播。丢弃最旧记录，避免包体随操作次数无限增长。
    if (event_log_.size() > kEventHistoryLimit) {
        event_log_.erase(event_log_.begin());
    }
}

void GameSession::SpawnInitialOrders() {
    if (level_.order_sequence.empty()) {
        return;
    }
    // 开局、交付与超时复用补单逻辑。对菜谱序列取模，订单编号则持续递增。
    const size_t capacity = static_cast<size_t>(std::clamp(level_.max_orders, 2, 4));
    while (orders_.size() < capacity) {
        const RecipeId id = level_.order_sequence[next_recipe_index_ % level_.order_sequence.size()];
        ++next_recipe_index_;
        // 双食材菜要多走一趟切配、加热、合盘路线。只延长这张小票，不改变关卡总时长。
        const bool double_dish = RecipeBook::Get(id).required_foods.size() > 1;
        const float seconds = level_.order_seconds + (double_dish ? kExtraPrepSeconds : 0.f);
        orders_.push_back({next_order_id_++, id, seconds, seconds});
    }
}

}  // namespace kitchen
