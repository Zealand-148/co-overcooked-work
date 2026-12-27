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
GameSession::GameSession(LevelId level_id, int player_count, const std::vector<RecipeId>& menu)
    : level_(menu.empty() ? BuildLevel(level_id) : BuildLevel(level_id, menu)),
      player_count_(std::clamp(player_count, 1, 2)) {
    Reset();
}

void GameSession::Reset() {
    phase_ = Phase::Lobby;
    revenue_ = 0;
    mission_completed_ = false;
    // 重开也是新状态。保留原版本号并在末尾递增，避免客户端把新大厅当成过期快照。
    remaining_seconds_ = level_.duration_seconds;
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
    AddEvent("WASD / 方向键移动    Shift 冲刺    E / 空格取放    P 暂停");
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
        case StationType::Customer:
            result = TakeOrder(player);
            break;
        case StationType::TomatoSource:
        case StationType::EggSource:
        case StationType::RiceSource:
        case StationType::WingSource:
        case StationType::RibSource:
        case StationType::MinceSource:
        case StationType::TeaSource:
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
        case StationType::Mixer:
        case StationType::Soup:
        case StationType::Wok:
        case StationType::RiceCooker:
        case StationType::Fryer:
        case StationType::Glaze:
        case StationType::Steamer:
        case StationType::Seasoning:
        case StationType::Oven:
        case StationType::Brewer:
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
    // erase 返回下一个有效迭代器。超时只释放名额，柜台外的顾客尚未交单。
    for (auto it = orders_.begin(); it != orders_.end();) {
        it->remaining_seconds -= delta_seconds;
        if (it->remaining_seconds <= 0.0F) {
            AddEvent("订单 #" + std::to_string(it->id) + " 已超时，未收款");
            it = orders_.erase(it);
        } else {
            ++it;
        }
    }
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
    const Ingredient ingredient = Supply(station.type);
    if (player.held_item) {
        const auto& item = *player.held_item;
        if (item.kind != ItemKind::Food || item.ingredient != ingredient) {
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
    auto& hand = player.held_item;
    const auto type = station.type;
    if (station.IsProcessing())
        return ActionResult::Reject(RejectCode::NotReady, StationName(type) + "加工中，请稍候");
    if (!hand && !station.item)
        return ActionResult::Reject(RejectCode::HandsEmpty, "先取食材再加工");

    // 从同一批次取一份。装盘失败时保留全部份数和火候。
    if (station.item && (!hand || hand->kind == ItemKind::Plate)) {
        const Item portion = *station.item;
        auto result = ActionResult::Ok(portion.IsBurnt() ? "取出焦菜，请送回收桶" :
                                       "取走" + IngredientName(portion.ingredient));
        if (hand) {
            result = HandleAssembly(player, station);
            if (!result.accepted) return result;
        } else {
            hand.swap(station.item);
        }
        if (station.portions > 1) {
            --station.portions;
            station.item = portion;
        } else {
            station.portions = 0;
            station.elapsed = 0;
        }
        return result;
    }
    if (hand->kind != ItemKind::Food || hand->IsBurnt())
        return ActionResult::Reject(RejectCode::NeedsFood, "请使用合适的食材，焦物送回收桶");
    const auto food = hand->ingredient;
    const Process* rule = nullptr;
    if (station.item) {
        rule = FindProcess(type, station.item->ingredient, food);
        if (!rule)
            return ActionResult::Reject(RejectCode::StationOccupied, "配料不符或工位已占用");
        station.second = food;
        hand.reset();
    } else {
        rule = FindProcess(type, food);
        const auto missing = MissingInput(type, food);
        if (!rule && missing == Ingredient::None)
            return ActionResult::Reject(RejectCode::NeedsFood,
                StationName(type) + "不能直接处理" + IngredientName(food));
        station.item.swap(hand);
        if (!rule) return ActionResult::Ok("已放入" + IngredientName(food) + "，还差" + IngredientName(missing));
    }
    station.elapsed = 0;
    station.portions = 0;
    return ActionResult::Ok(std::string("开始") + rule->verb + (rule->grace ? "，完成后请及时取出" : ""));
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
    if (plate.foods.size() >= kPlateCapacity) {
        return ActionResult::Reject(RejectCode::StationOccupied, "餐盘已满，请核对菜谱");
    }
    // 不让重复食材或不兼容的拼盘锁死成品。与实时订单无关，允许提前备菜。
    Item candidate = plate;
    candidate.foods.push_back(food);
    const auto& menu = level_.order_sequence;
    if (std::none_of(menu.begin(), menu.end(), [&](RecipeId id) {
            return RecipeBook::Fits(candidate, id);
        })) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "无法装盘，检查食材工序和配方");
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
        return ActionResult::Reject(RejectCode::HandsEmpty, "请端上餐盘或拿好奶茶再交付");
    }
    // 先识别手中的焦菜，即使它没有装盘，也应提示直接清理。
    if (player.held_item->IsBurnt()) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "烧焦菜品不可交付，请去回收桶清理");
    }
    if (!RecipeBook::Matches(*player.held_item, RecipeId::MilkTea) &&
        (player.held_item->kind != ItemKind::Plate || player.held_item->foods.empty())) {
        return ActionResult::Reject(RejectCode::WrongRecipe, "请先装盘，单点奶茶可直接交付");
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
                                    "没有对应订单，先暂存餐品并到接单口接单");
    }
    // erase 使被删除的迭代器失效。先保留日志和收款所需的值，再结算一次。
    const uint64_t order_id = match->id;
    const int price = RecipeBook::Get(match->recipe).price;
    const bool first_mission = !mission_completed_ && match->recipe == level_.mission_recipe;
    orders_.erase(match);
    revenue_ += price;
    std::string message = "交付订单 #" + std::to_string(order_id) + "，收款 " + std::to_string(price) + " 元";
    // 仅在有效订单结算后发奖。标记归会话所有，双人合作中另一位玩家也无法重复领取。
    if (first_mission) {
        mission_completed_ = true;
        revenue_ += kMissionBonus;
        message += " · " + level_.mission_name + " 补贴 +" + std::to_string(kMissionBonus) + " 元";
    }
    player.held_item.reset();
    // Interact 统一把反馈写进事件日志，避免每次交单产生两条提示。
    return ActionResult::Ok(std::move(message));
}

void GameSession::AdvanceStation(Station& station, float delta_seconds) {
    const Process* p = CurrentProcess(station);
    if (!p || (station.portions && !p->grace)) return;
    constexpr float tolerance = 0.00002f; // 30 Hz 累计误差
    station.elapsed += delta_seconds;
    if (p->grace && station.elapsed + tolerance >= p->seconds + p->grace) {
        station.item = Item::Food(Ingredient::Burnt);
        station.second = Ingredient::None;
        station.elapsed = 0;
        station.portions = 0;
        AddEvent("食物烧焦了！请清理" + StationName(station.type));
    } else if (!station.portions && station.elapsed + tolerance >= p->seconds) {
        station.elapsed = p->grace ? std::max(p->seconds, station.elapsed) : p->seconds;
        station.item = Item::Food(p->output);
        station.second = Ingredient::None;
        station.portions = p->portions;
        AddEvent(std::string(p->verb) + "完成：" + IngredientName(p->output) +
                 (p->grace ? "，尽快取出" : ""));
    }
}

void GameSession::AddEvent(std::string event) {
    event_log_.push_back(std::move(event));
    // 事件会随快照广播。丢弃最旧记录，避免包体随操作次数无限增长。
    if (event_log_.size() > kEventHistoryLimit) {
        event_log_.erase(event_log_.begin());
    }
}

ActionResult GameSession::TakeOrder(const Player& player) {
    if (player.held_item)
        return ActionResult::Reject(RejectCode::HandsFull, "先把物品放在备料台，空手接单");
    if (orders_.size() >= static_cast<size_t>(level_.max_orders))
        return ActionResult::Reject(RejectCode::StationOccupied, "订单栏已满，先出餐再接下一单");

    // 房主按交互顺序发出唯一的排队号，只有成功接过的餐票才开始计时。
    const auto id = next_order_id_++;
    const RecipeId dish = level_.Request(id);
    const Recipe& recipe = RecipeBook::Get(dish);
    const float seconds = recipe.seconds;
    orders_.push_back({id, dish, seconds, seconds});
    return ActionResult::Ok("接到订单 #" + std::to_string(id) + "  " + recipe.name +
                            "  " + std::to_string(recipe.price) + " 元");
}

}  // namespace kitchen
