#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <vector>

#include "core/GameSession.h"
#include "net/LanTransport.h"

using namespace kitchen;

namespace {

// 每个 Check 表示一条可独立解释的规则，抛出的信息由 main 统一报告。
int assertions = 0;

void Check(bool condition, const std::string& message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}

// 模板接收不同类型的 lambda，验证非法输入能走到异常处理分支。
template <typename Function>
void CheckInvalid(Function function, const std::string& message) {
    bool raised = false;
    try {
        function();
    } catch (const std::exception&) {
        raised = true;
    }
    Check(raised, message);
}

// 以小步推进游戏时间。无需真实等待，也不绕过暂停或烧焦判定。
void Advance(GameSession& session, float seconds) {
    const int steps = static_cast<int>(std::ceil(seconds / 0.025F));
    for (int i = 0; i < steps; ++i) session.Tick(seconds / static_cast<float>(steps));
}

// 向目标持续发送方向输入，通过真实碰撞逻辑抵达，失败时设步数上限防止测试挂起。
void MoveTo(GameSession& session, float target_x, float target_y) {
    for (int step = 0; step < 3000; ++step) {
        const Vec2 start = session.players()[0].position;
        const float dx = target_x - start.x;
        const float dy = target_y - start.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (distance < 2.0F) {
            session.SetDirection(0, 0.0F, 0.0F);
            return;
        }
        session.SetDirection(0, dx / distance, dy / distance);
        session.Tick(std::min(0.025F, distance / kPlayerSpeed));
    }
    throw std::runtime_error("Navigation could not reach requested test waypoint");
}

// 重载让测试既能指定单个点，也能按顺序经过多个拐点绕开障碍。
void MoveTo(GameSession& session, const Vec2& waypoint) {
    MoveTo(session, waypoint.x, waypoint.y);
}

void MoveTo(GameSession& session, std::initializer_list<Vec2> waypoints) {
    for (const Vec2& waypoint : waypoints) MoveTo(session, waypoint.x, waypoint.y);
}

const Player& PlayerState(GameSession& session) { return session.players().at(0); }

// 这两个助手重现学苑食堂的先放盘路线，后续用例在取走切好的大排后分支。
void PreparePlate(GameSession& session) {
    MoveTo(session, {{390, 450}, {270, 450}, {270, 135}});
    const ActionResult plate_pick = session.Interact(0);
    Check(plate_pick.accepted, "Plate source failed: " + plate_pick.message +
          "; position " + std::to_string(PlayerState(session).position.x) + "," +
          std::to_string(PlayerState(session).position.y));
    MoveTo(session, {490, 135});
    Check(session.Interact(0).accepted, "Plate should be placeable on assembly station");
}

void FetchAndCutPorkChop(GameSession& session) {
    MoveTo(session, {{340, 135}, {340, 450}, {110, 450}});
    Check(session.Interact(0).accepted, "Pork chop source should give a pork chop");
    MoveTo(session, {560, 450});
    Check(session.Interact(0).accepted, "Food should enter cutting board");
    Advance(session, 2.6F);
    Check(session.Interact(0).accepted, "Cut food should be taken from board");
    Check(PlayerState(session).held_item->chopped, "Cutting must change ingredient state");
}

// 验证 UI 与规则共用的指向结果，尤其是触及范围边界及多个工位完全等距时。
void TestStationTargeting() {
    GameSession session(LevelId::SunnyKitchen);
    session.StartGame(0);
    const auto& stations = session.stations();
    Check(!NearestStation(PlayerState(session), stations) &&
          session.Interact(0).code == RejectCode::OutOfRange,
          "A player away from counters must see no target and cannot interact");
    MoveTo(session, {110, 450});
    const auto snapshot = SnapshotFromJson(SnapshotToJson(session, 1));
    const Station* target = NearestStation(snapshot.players[0], snapshot.stations);
    Check(target && target->type == StationType::PorkChopSource &&
          session.Interact(0).accepted && PlayerState(session).held_item->ingredient == Ingredient::PorkChop,
          "The highlighted snapshot station must agree with authoritative pickup");

    Player probe;
    const std::vector<Station> isolated{stations.front()};
    const Station& source = isolated.front();
    probe.position = {source.center.x + source.half_size.x + kInteractRange, source.center.y};
    Check(NearestStation(probe, isolated) == &source, "The exact station edge range must be inclusive");
    probe.position.x += 1.0F;
    Check(!NearestStation(probe, isolated), "One step beyond the usable area must release selection");
    probe.position = {source.center.x + source.half_size.x + 32.0F,
                      source.center.y + source.half_size.y + 32.0F};
    Check(!NearestStation(probe, isolated), "A diagonal corner must respect radial reach");

    // 人工构造等距工位，交换存储顺序后仍由编号确定同一目标。
    std::vector<Station> pair{stations[0], stations[1]};
    pair[1].center.x = pair[0].center.x + 120.0F;
    probe.position = {pair[0].center.x + 60.0F, pair[0].center.y};
    Check(NearestStation(probe, pair) == &pair[0], "Station id resolves equal distance");
    std::swap(pair[0], pair[1]);
    Check(NearestStation(probe, pair) == &pair[1], "Selection must not rely on vector order");
    probe.connected = false;
    Check(!NearestStation(probe, pair), "Disconnected players cannot select a station");
}

// 用真实方向指令和 30 Hz 时间步跟随折点。允许距折点 3 单位切换方向，
// 既不传送到目标，也不在测试里越过碰撞判定。
bool FollowRoute(GameSession& session, int station_id, int seat = 0) {
    const auto& player = session.players().at(seat);
    const auto route = RouteToStation(session.level(), player, station_id);
    if (route.empty()) return false;
    Vec2 previous = player.position;
    for (const Vec2& waypoint : route) {
        // 两坐标中必须恰有一个变化，排除斜穿障碍或重复起点。
        if ((previous.x == waypoint.x) == (previous.y == waypoint.y)) return false;
        previous = waypoint;
        int frames = 0;
        while (DistanceSquared(player.position, waypoint) > 3.0F * 3.0F) {
            if (++frames > 300) return false;  // 超过横穿整张地图的时间，说明卡在障碍旁。
            const float distance = std::sqrt(DistanceSquared(player.position, waypoint));
            const float braking = std::max(14.f, distance);
            session.SetDirection(seat, (waypoint.x - player.position.x) / braking,
                                 (waypoint.y - player.position.y) / braking);
            session.Tick(kFixedStep);
            if (!IsWalkable(session.level(), player.position)) return false;
        }
    }
    session.SetDirection(seat, 0.0F, 0.0F);
    const Station* arrived = NearestStation(player, session.stations());
    if (!arrived || arrived->id != station_id)
        std::cerr << "Wrong destination at " << player.position.x << "," << player.position.y << std::endl;
    return arrived && arrived->id == station_id && RouteToStation(session.level(), player, station_id).empty();
}

void TestRoutesToStations() {
    for (LevelId id : {LevelId::SunnyKitchen, LevelId::IslandKitchen}) {
        GameSession tour(id);
        tour.StartGame(0);
        // 同一个工位既从出生点单独测试，也从上一站的真实停靠位置继续前往。
        for (const Station& station : tour.level().stations) {
            GameSession fresh(id);
            fresh.StartGame(0);
            Check(FollowRoute(fresh, station.id) && FollowRoute(tour, station.id),
                  tour.level().name + " could not walk to station #" + std::to_string(station.id));
        }
    }
    GameSession session(LevelId::SunnyKitchen);
    session.StartGame(0);
    Check(RouteToStation(session.level(), PlayerState(session), 999).empty(),
          "An unknown station must not create a route");
    KitchenLevel blocked = session.level();
    blocked.walls.push_back({{350, 290}, {8, 290}});
    Check(RouteToStation(blocked, PlayerState(session), 1).empty(),
          "A full-height wall must block access to the pork chop station");
    // 手动贴住食材箱侧面的墙角后仍须能找路离开。
    MoveTo(session, {{408, 450}, {408, 560}});
    Check(FollowRoute(session, 1), "A player near the top wall must be able to leave the narrow gap");
}

// 走完学苑食堂的取料、加工、装盘和出餐路径，检查一次交付只更改一张订单。
void TestRecipesAndDelivery() {
    GameSession session(LevelId::SunnyKitchen, 1);
    Check(!session.Interact(0).accepted, "Lobby interaction must be rejected");
    Check(session.StartGame(0).accepted, "Single player starts without network");
    const size_t order_capacity = static_cast<size_t>(BuildLevel(LevelId::SunnyKitchen).max_orders);
    Check(session.orders().size() == order_capacity, "Multiple independent orders must be visible");
    PreparePlate(session);
    FetchAndCutPorkChop(session);
    MoveTo(session, {780, 450});
    Check(session.Interact(0).accepted, "Chopped food should enter stove");
    // 精确走完 120 个 30 Hz 时间步，防止显示已满时还要额外等一帧。
    for (int frame = 0; frame < 120; ++frame) session.Tick(kFixedStep);
    Check(session.Interact(0).accepted, "Cooked food should be collected");
    Check(PlayerState(session).held_item->heat == HeatState::Cooked, "Heat should finish at 4 seconds");
    MoveTo(session, {{780, 200}, {490, 135}});
    const ActionResult combined = session.Interact(0);
    Check(combined.accepted && combined.message.find(RecipeBook::Get(RecipeId::BraisedChop).name) !=
          std::string::npos, "Assembly feedback must name the plate now held by the player");
    Check(RecipeBook::Matches(*PlayerState(session).held_item, RecipeId::BraisedChop),
          "Plate should exactly match braised pork chop");
    MoveTo(session, {800, 135});
    Check(session.Interact(0).accepted, "Braised pork chop delivery should succeed");
    Check(session.score() == 100 && !PlayerState(session).held_item.has_value(),
          "Delivery awards exactly one order and releases held plate");
    Check(session.orders().size() == order_capacity && session.orders()[0].id == 2,
          "Only the matching order should be removed and a new one issued");

    Check(!session.mission_completed() && session.orders().back().recipe == RecipeId::NanchangNoodles,
          "Sunny kitchen must offer Nanchang noodles next without granting an unrelated mission");

    const Item plate = [] {
        Item item = Item::Plate();
        item.foods.push_back(Item::Food(Ingredient::PorkChop));
        return item;
    }();
    Check(!RecipeBook::Matches(plate, RecipeId::BraisedChop), "Raw food cannot match prepared recipe");
    Check(!RecipeBook::Matches(plate, RecipeId::OilNoodles), "Wrong ingredient cannot match recipe");
    Check(!RecipeBook::Matches(plate, RecipeId::AlumniCombo), "Missing second ingredient cannot match");
    const auto& recipes = RecipeBook::All();
    Check(recipes.size() == 4, "All four campus dishes should be registered");
    Check(recipes[2].required_foods.size() == 2, "Alumni combo must combine two ingredients");
    Item noodles = Item::Plate();
    noodles.foods = RecipeBook::Get(RecipeId::OilNoodles).required_foods;
    Check(noodles.foods.size() == 1 && noodles.foods[0].ingredient == Ingredient::Dough &&
          RecipeBook::Matches(noodles, RecipeId::OilNoodles) &&
          !RecipeBook::Matches(noodles, RecipeId::NanchangNoodles),
          "Oil noodles need prepared dough, Nanchang noodles also need greens");
    CheckInvalid([] { RecipeBook::Get(static_cast<RecipeId>(999)); },
                 "An unknown recipe must not default to braised pork chop");
}

// 秋谷苑首批 #1 与 #4 都是校友套餐。先放青菜再拿餐盘，试交错单，补大排后再次出餐。
void TestIslandCombinationAndOrderPriority() {
    GameSession session(LevelId::IslandKitchen);
    session.StartGame(0);
    auto prepare = [&](float source_x) {
        MoveTo(session, {{360, 450}, {source_x, 450}});
        Check(session.Interact(0).accepted, "Island ingredient pickup failed");
        MoveTo(session, {515, 450});
        Check(session.Interact(0).accepted, "Island cutting failed");
        Advance(session, kCutSeconds + 0.1F);
        Check(session.Interact(0).accepted, "Island chopped food pickup failed");
        MoveTo(session, {795, 450});
        Check(session.Interact(0).accepted, "Island heating failed");
        Advance(session, kCookSeconds + 0.1F);
        Check(session.Interact(0).accepted, "Island cooked food pickup failed");
        MoveTo(session, {{850, 450}, {850, 130}, {485, 130}});
        Check(session.Interact(0).accepted, "Island assembly failed");
    };
    prepare(220);  // 台上只有一份加工好的青菜。
    MoveTo(session, {270, 130});
    Check(session.Interact(0).accepted, "Could not collect a plate for the greens");
    MoveTo(session, {485, 130});
    Check(session.Interact(0).accepted && PlayerState(session).held_item->foods.size() == 1,
          "A held plate must collect the food on the counter");
    MoveTo(session, {{900, 130}, {900, 360}, {920, 360}});
    Check(session.Interact(0).code == RejectCode::OrderUnavailable &&
          PlayerState(session).held_item.has_value() && session.score() == 0,
          "Submitting a partial dish must preserve the plate and score");
    Check(!session.mission_completed(), "A rejected dish cannot complete a mission");

    // 取回被拒的原餐盘并放回台面，以倒序添加大排验证食材匹配与摆放先后无关。
    MoveTo(session, {{900, 360}, {900, 130}, {485, 130}});
    Check(session.Interact(0).accepted, "Could not put down a partial dish");
    MoveTo(session, {360, 130});
    prepare(110);
    Check(RecipeBook::Matches(*PlayerState(session).held_item, RecipeId::AlumniCombo),
          "Reverse ingredient order must still match an alumni combo");
    MoveTo(session, {{900, 130}, {900, 360}, {920, 360}});
    Check(session.Interact(0).accepted && session.score() == 200,
          "Serving a combined dish must grant exactly one reward");
    Check(session.orders().size() == 4 && session.orders().front().id == 2 &&
          session.orders()[2].id == 4 && session.orders().back().id == 5,
          "Identical deadlines must consume only the earlier order and append a fresh one");
    Check(!session.mission_completed() && session.orders().back().recipe == RecipeId::OilNoodles,
          "The alumni combo is not the island mission, and the fifth order must offer oil noodles");
}

// 用同一套工位操作完成两种双食材任务，仅第二份原料因关卡不同而变化。
// 走位、取料、计时和出餐全部经公开接口执行，不能直接注入餐盘或改分数。
ActionResult ServeMissionDish(GameSession& session, int second_source) {
    auto use = [&](int id) {
        const Station* nearby = NearestStation(PlayerState(session), session.stations());
        if ((!nearby || nearby->id != id) && !FollowRoute(session, id)) {
            throw std::runtime_error("Mission route failed at station #" + std::to_string(id));
        }
        const ActionResult action = session.Interact(0);
        if (!action.accepted) {
            throw std::runtime_error("Mission interaction failed at #" + std::to_string(id) + ": " + action.message);
        }
        return action;
    };
    auto prepare = [&](int source) {
        use(source);
        use(5);  // 切配台，等待完成后再取回。
        Advance(session, kCutSeconds + 0.1F);
        use(5);
        use(6);  // 炉灶。
        Advance(session, kCookSeconds + 0.1F);
        use(6);
        use(8);  // 将熟食装入台上的盘中，成品随即回到玩家手里。
    };
    use(4);  // 取空餐盘。
    use(8);
    prepare(2);  // 先装青菜，再放回同一个装盘台。
    use(8);
    prepare(second_source);
    return use(9);
}

void TestCampusMissions() {
    for (LevelId id : {LevelId::SunnyKitchen, LevelId::IslandKitchen}) {
        GameSession session(id);
        session.StartGame(0);
        const bool sunny = id == LevelId::SunnyKitchen;
        const RecipeId mission = sunny ? RecipeId::AlumniCombo : RecipeId::NanchangNoodles;
        const int second_source = sunny ? 1 : 3;  // 大排箱或面坯箱。
        const int base_points = sunny ? 200 : 180;
        Check(!session.mission_completed() && session.level().mission_recipe == mission &&
              session.level().mission_name == (sunny ? "校友返校" : "图书馆夜读"),
              "Each kitchen must start with its own pending mission");
        Check(session.orders()[sunny ? 2 : 1].recipe == mission,
              "Each campus mission must be available in the initial orders");

        const auto& ticket = session.orders()[sunny ? 2 : 1];
        const auto& simple = session.orders()[sunny ? 0 : 2];
        Check(ticket.initial_seconds == (sunny ? 75.f : 85.f) &&
              simple.initial_seconds == (sunny ? 55.f : 65.f),
              "Only dishes requiring the second preparation trip get 20 extra seconds");
        const auto first = ServeMissionDish(session, second_source);
        Check(session.mission_completed() && session.score() == base_points + 50 &&
              first.message.find(session.level().mission_name) != std::string::npos,
              "The first mission delivery must award and announce a 50 point bonus");
        const auto snapshot = SnapshotFromJson(SnapshotToJson(session, 1));
        Check(snapshot.mission_completed && snapshot.score == session.score(),
              "The guest snapshot must carry mission completion and the full score");

        // 推进游戏时钟直到下一份任务菜出现，再按原路线重做。
        auto offered = [&] {
            return std::any_of(session.orders().begin(), session.orders().end(),
                               [mission](const Order& order) { return order.recipe == mission; });
        };
        while (!offered() && session.phase() == Phase::Playing) session.Tick(kFixedStep);
        Check(offered(), "A second mission order must appear before the end of the level");
        const auto second = ServeMissionDish(session, second_source);
        Check(session.mission_completed() && session.score() == 2 * base_points + 50 &&
              second.message.find(session.level().mission_name) == std::string::npos,
              "A later delivery must score only its base points");
        session.Reset();
        Check(!session.mission_completed() && session.score() == 0 &&
              !SnapshotFromJson(SnapshotToJson(session, 2)).mission_completed,
              "Reset must clear both the mission bonus and its snapshot flag");
    }
}

// 反复点按加工台时不应取回半成品，暂停后各类计时与位置也必须保持不动。
void TestHandsProcessingBurnAndRestart() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    MoveTo(session, {110, 450});
    session.Interact(0);
    const Item original = *PlayerState(session).held_item;
    const int score = session.score();
    Check(session.Interact(0).accepted && !PlayerState(session).held_item, "Can return untouched pork");
    Check(session.Interact(0).accepted, "Can fetch pork again");
    MoveTo(session, {220, 450});
    Check(session.Interact(0).code == RejectCode::HandsFull, "Cannot return pork to a greens crate");
    Check(PlayerState(session).held_item->ingredient == original.ingredient && session.score() == score,
          "Rejected command cannot mutate hand or score");
    MoveTo(session, {780, 450});
    Check(session.Interact(0).code == RejectCode::NotReady, "Heating must require prior chopping");
    Check(PlayerState(session).held_item.has_value(), "Invalid stove operation cannot consume food");
    MoveTo(session, {560, 450});
    session.Interact(0);
    Advance(session, 1.0F);
    const Station* board = NearestStation(PlayerState(session), session.stations());
    Check(board && board->IsProcessing() && session.Interact(0).code == RejectCode::NotReady &&
          !PlayerState(session).held_item && board->elapsed > 0.9F,
          "An accidental second tap must keep the chopping progress");
    Advance(session, 1.6F);
    Check(session.Interact(0).accepted, "Chopping should finish without restarting the timer");
    MoveTo(session, {780, 450});
    session.Interact(0);
    Advance(session, 3.0F);
    const Station* stove = NearestStation(PlayerState(session), session.stations());
    Check(stove && stove->type == StationType::Stove && stove->IsProcessing() &&
          session.Interact(0).code == RejectCode::NotReady && stove->elapsed > 2.9F,
          "An accidental second tap must keep the cooking progress");
    session.SetPaused(0, true);
    const float level_time = session.remaining_seconds();
    const float order_time = session.orders().at(0).remaining_seconds;
    // 工位编号和容器下标不同。直接使用选中的炉灶，避免误读闲置切配台的 0 秒。
    const float processing_time = stove->elapsed;
    const Vec2 position = PlayerState(session).position;
    session.Tick(20.0F);
    Check(session.remaining_seconds() == level_time && session.orders().at(0).remaining_seconds == order_time,
          "Pause must freeze level and order timers");
    Check(stove->elapsed == processing_time && PlayerState(session).position.x == position.x,
          "Pause must freeze processing and player position");
    Check(!session.Interact(0).accepted && !session.SetDirection(0, 1, 0).accepted,
          "Pause must reject gameplay actions without side effects");
    session.SetPaused(0, false);
    // 一次 Tick 同时跨过熟、焦两个节点，最终必须能取出焦菜。
    session.Tick(kBurnSeconds - processing_time);
    session.Interact(0);
    Check(PlayerState(session).held_item->IsBurnt(), "Food left after cooking must burn");
    MoveTo(session, {800, 135});
    const ActionResult burnt = session.Interact(0);
    Check(!burnt.accepted && burnt.message.find("回收桶") != std::string::npos && session.score() == 0,
          "Burnt food must direct the player to trash without scoring");
    MoveTo(session, {1030, 135});
    Check(session.Interact(0).accepted && !PlayerState(session).held_item.has_value(),
          "Trash must clear burnt items");
    session.SetPaused(0, true);
    session.StartGame(0);
    Check(session.phase() == Phase::Paused, "Game cannot be silently restarted as if it began");
    session.SetPaused(0, false);
    Advance(session, 180.0F);
    Check(session.phase() == Phase::Finished && !session.won(), "Level must finish with pass/fail result");
}

// 分别迎面撞工位和中央墙体，再喂入非有限值、越界席位，验证边界保护。
void TestCollisionsAndInvalidInput() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    MoveTo(session, {560, 450});
    session.SetDirection(0, 0.0F, 1.0F);
    Advance(session, 1.0F);
    Check(PlayerState(session).position.y <= 462.01F, "Station collision must block crossing");
    MoveTo(session, {390, 450});
    MoveTo(session, {560, 390});
    session.SetDirection(0, 0.0F, -1.0F);
    Advance(session, 1.0F);
    Check(PlayerState(session).position.y >= 345.9F, "Wall collision must block crossing");
    session.SetDirection(0, std::numeric_limits<float>::quiet_NaN(),
                       std::numeric_limits<float>::infinity());
    session.SetDirection(0, 100.0F, 100.0F);
    Advance(session, 0.1F);
    Check(std::isfinite(PlayerState(session).position.x) && std::isfinite(PlayerState(session).position.y),
          "Non-finite and oversized input cannot produce corrupt position");
    Check(!session.Interact(99).accepted, "Invalid player ID must be rejected");
    session.Reset();
    Check(session.score() == 0 && session.orders().empty() && session.phase() == Phase::Lobby,
          "Restart must reset score, orders and phase");
    Check(session.stations().size() == BuildLevel(LevelId::SunnyKitchen).stations.size(),
          "Restart must restore every workstation");
}

// 先验证正常快照往返，再每次仅改动一个字段，保证失败原因可以定位。
void TestProtocolAndRoomConcurrency() {
    GameSession session(LevelId::IslandKitchen, 1);
    session.StartGame(0);
    session.Tick(0.1F);
    const GameSnapshot snapshot = SnapshotFromJson(SnapshotToJson(session, 4));
    Check(snapshot.level_id == LevelId::IslandKitchen && snapshot.players.size() == 1,
          "Snapshot round-trip preserves level and players");
    Check(snapshot.stations.size() == BuildLevel(LevelId::IslandKitchen).stations.size(),
          "Snapshot preserves distinct second-map station layout");
    CheckInvalid([] { DecodeMessage("{broken"); }, "Malformed JSON must be rejected");
    CheckInvalid([] { DecodeMessage("[]"); }, "Non-object packet must be rejected");
    CheckInvalid([] { DecodeMessage("{\"protocol\":999,\"type\":\"join\"}"); },
                 "Unknown protocol must be rejected");
    CheckInvalid([] { DecodeMessage(R"({"protocol":1,"type":"join"})"); },
                 "Version one clients cannot interpret the new campus dishes");
    CheckInvalid([] { DecodeMessage(R"({"type":"join"})"); },
                 "An unversioned client cannot assume a compatible recipe table");
    Json too_large = {{"protocol", kProtocolVersion}, {"type", "join"},
                      {"data", std::string(kMaxPacketBytes + 1, 'x')}};
    CheckInvalid([&] { EncodeMessage(too_large); }, "Oversized packet must be rejected");
    const std::string deep = "{\"protocol\":3,\"type\":\"join\",\"data\":" +
        std::string(kMaxJsonNestingDepth + 1, '[') +
        std::string(kMaxJsonNestingDepth + 1, ']') + "}";
    CheckInvalid([&] { DecodeMessage(deep); },
                 "Excessively nested JSON must be rejected instead of exhausting the stack");
    Json brackets = {{"protocol", kProtocolVersion}, {"type", "join"}, {"name", std::string(200, '[')}};
    const Json parsed_brackets = DecodeMessage(EncodeMessage(brackets));
    Check(parsed_brackets.at("name") == brackets.at("name"),
          "Brackets inside JSON strings must not count toward nesting depth");
    Json command = CommandToJson({"interact", 1, 0, 0, false});
    command["x"] = std::numeric_limits<float>::quiet_NaN();
    CheckInvalid([&] { CommandFromJson(command); }, "NaN input must be rejected by finite-number checks");

    command["x"] = 0.0F;
    command["sequence"] = -1;
    CheckInvalid([&] { CommandFromJson(command); },
                 "A negative sequence must not wrap into an unsigned command id");

    // 玩家下标、碰撞盒、计时器都直接驱动界面，应在反序列化阶段拒绝失真的快照。
    const Json baseline = SnapshotToJson(session, 4);
    Check(kProtocolVersion == 3 && !snapshot.mission_completed &&
          snapshot.orders.at(1).recipe == RecipeId::NanchangNoodles,
          "Protocol three must carry campus dishes and a pending mission");
    CheckInvalid([] { DecodeMessage(R"({"protocol":2,"type":"join"})"); }, "V2 cannot infer new counters");
    Json bad_player = baseline;
    bad_player["players"][0]["facing"] = 4;
    CheckInvalid([&] { SnapshotFromJson(bad_player); }, "Reject out-of-bounds chef frame");
    bad_player = baseline;
    bad_player["players"][0]["stamina"] = -1;
    CheckInvalid([&] { SnapshotFromJson(bad_player); }, "Reject invalid stamina");
    Json bad_mission = baseline;
    bad_mission.erase("mission_completed");
    CheckInvalid([&] { SnapshotFromJson(bad_mission); }, "The mission flag is required");
    bad_mission["mission_completed"] = 1;
    CheckInvalid([&] { SnapshotFromJson(bad_mission); }, "The mission flag must be a boolean");
    bad_mission["mission_completed"] = true;
    CheckInvalid([&] { SnapshotFromJson(bad_mission); }, "Zero points cannot cover the mission reward");
    bad_mission["score"] = 230;
    bad_mission["phase"] = static_cast<int>(Phase::Lobby);
    CheckInvalid([&] { SnapshotFromJson(bad_mission); }, "Lobby snapshots cannot carry a completed mission");
    Json unknown_dish = baseline;
    unknown_dish["orders"][0]["recipe"] = 4;
    CheckInvalid([&] { SnapshotFromJson(unknown_dish); }, "Reject ids beyond the four supported dishes");
    Json duplicated_players = baseline;
    duplicated_players["players"][0]["id"] = 1;
    CheckInvalid([&] { SnapshotFromJson(duplicated_players); },
                 "Snapshot must reject duplicate player ids");
    Json oversized_box = baseline;
    oversized_box["stations"][0]["hx"] = 999.0F;
    CheckInvalid([&] { SnapshotFromJson(oversized_box); },
                 "Snapshot must reject tampered station hit box");
    Check(!baseline["orders"].empty() && baseline["orders"][0]["initial"].get<float>() > 0.0F,
          "Playing snapshot must carry timed orders");
    Json reversed_timer = baseline;
    reversed_timer["orders"][0]["remaining"] = 500.0F;
    CheckInvalid([&] { SnapshotFromJson(reversed_timer); },
                 "Snapshot must reject an order whose remaining time exceeds its initial time");
    Json negative_score = baseline;
    negative_score["score"] = -1;
    CheckInvalid([&] { SnapshotFromJson(negative_score); },
                 "Snapshot must reject a negative score");
    Json zero_order_id = baseline;
    zero_order_id["orders"][0]["id"] = 0;
    CheckInvalid([&] { SnapshotFromJson(zero_order_id); },
                 "Snapshot must reject a zero order id");
    Json duplicate_order_ids = baseline;
    duplicate_order_ids["orders"][0]["id"] = 77;
    duplicate_order_ids["orders"][1]["id"] = 77;
    CheckInvalid([&] { SnapshotFromJson(duplicate_order_ids); },
                 "Snapshot must reject duplicate order ids");
    Json forged_target = baseline;
    forged_target["target"] = 1;
    CheckInvalid([&] { SnapshotFromJson(forged_target); },
                 "Snapshot must reject a tampered target score");
    Json won_without_score = baseline;
    won_without_score["won"] = true;
    CheckInvalid([&] { SnapshotFromJson(won_without_score); },
                 "Snapshot must reject a won flag that contradicts the score");
    Json overlong_remaining = baseline;
    overlong_remaining["remaining"] = 999.0F;
    CheckInvalid([&] { SnapshotFromJson(overlong_remaining); },
                 "Snapshot must reject remaining time above the level duration");

    RoomController room(LevelId::SunnyKitchen, true);
    const JoinDecision guest = room.Join("伙伴", "");
    Check(guest.accepted, "A guest should join LAN room");
    Check(guest.last_sequence == 0, "A brand new guest starts with no consumed sequence");
    Check(!room.Join("伙伴", guest.token).accepted, "Connected token must reject duplicate sessions");
    Check(!room.Join("第二台", "").accepted, "Room must reject third concurrent player");
    Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted, "Host must ready");
    Check(room.Apply(1, {"ready", 2, 0, 0, true}).accepted, "Guest must ready");
    Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted, "Retransmitted ready is harmless");
    Check(!room.Apply(1, {"start", 3, 0, 0, false}).accepted, "Guest cannot force start");
    Check(room.Apply(0, {"start", 3, 0, 0, false}).accepted, "Both-ready room starts");

    // 三个工作线程并发推进、发指令和读取快照。合并后再由主线程断言，不让计数器产生竞争。
    std::atomic<bool> failed{false};
    std::vector<std::thread> workers;
    for (int worker = 0; worker < 3; ++worker) {
        workers.emplace_back([&, worker] {
            try {
                for (int index = 0; index < 180; ++index) {
                    if (worker == 0) {
                        room.Tick(1.0F / 60.0F);
                    } else {
                        room.Apply(worker, {"move", static_cast<uint64_t>(10 + index),
                                            0.2F, 0.1F, false});
                        const auto state = room.SnapshotMessage();
                        if (state["type"] != "snapshot") throw std::runtime_error("Invalid concurrent snapshot");
                    }
                }
            } catch (...) {
                failed = true;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    Check(!failed && room.Snapshot().phase == Phase::Playing, "Concurrent commands and snapshots are safe");
    const uint64_t restart_before = room.Snapshot().revision;
    Check(room.Apply(0, {"restart", 4, 0, 0, false}).accepted, "Host must be able to restart from playing");
    const GameSnapshot restarted = room.Snapshot();
    Check(restarted.phase == Phase::Lobby && restarted.revision > restart_before,
          "Restart must publish a strictly newer revision so peers accept it");
    Check(restarted.players[1].connected, "A connected guest must keep its seat after restart");
    // 重开回到大厅，在线席位仍保留，后续命令序号必须高于并发段中已消费的序号。
    Check(room.Apply(0, {"ready", 1000, 0, 0, true}).accepted, "Host must ready again after restart");
    Check(room.Apply(1, {"ready", 1001, 0, 0, true}).accepted, "Guest must ready again after restart");
    Check(room.Apply(0, {"start", 1002, 0, 0, false}).accepted, "Room must start again after restart");
    Check(room.Snapshot().phase == Phase::Playing, "Restarted room must be playable again");
    room.MarkConnected(1, false);
    const GameSnapshot disconnected = room.Snapshot();
    Check(!disconnected.players[1].connected && disconnected.stations.size() > 0,
          "Disconnect state must be part of authoritative snapshot");
    Check(!room.Join("新伙伴", "").accepted, "An empty token must not replace a reserved guest");
    Check(room.Join("伙伴", guest.token).accepted, "Token must restore an offline seat");
    const JoinDecision resumed = room.Join("伙伴", guest.token);
    Check(!resumed.accepted, "A restored seat cannot be joined twice while still connected");
    room.MarkConnected(1, false);
    const JoinDecision restored = room.Join("伙伴", guest.token);
    Check(restored.accepted && restored.last_sequence == 1001,
          "Reconnect must report the seat's last consumed sequence so new commands are accepted");
    Check(room.Apply(1, {"move", 1003, 0.1F, 0.1F, false}).accepted,
          "Commands after reconnect must continue above the reported sequence");
    room.MarkConnected(1, false);
    for (int elapsed = 0; elapsed < 236; ++elapsed) room.Tick(0.25F);
    Check(room.Join("伙伴", guest.token).accepted,
          "Token must still restore the seat just before the 60 s retention period ends");
    room.MarkConnected(1, false);
    for (int elapsed = 0; elapsed < 260; ++elapsed) room.Tick(0.25F);
    Check(!room.Join("伙伴", guest.token).accepted, "Token must expire after reconnect retention period");
    Check(room.Apply(0, {"restart", 1004}).accepted && !room.Join("伙伴", guest.token).accepted &&
          room.Join("新伙伴", "").accepted,
          "A restart must invalidate expired tokens and admit a fresh guest");
}

void TestChefMovement() {
    GameSession session(LevelId::SunnyKitchen);
    session.StartGame(0);
    const auto& chef = PlayerState(session);
    for (auto [x, y, face] : std::vector<std::tuple<float, float, Facing>>{
             {1.f, 0.f, Facing::Right}, {-1.f, 0.f, Facing::Left}, {0.f, 1.f, Facing::Up}, {0.f, -1.f, Facing::Down}}) {
        session.SetDirection(0, x, y);
        session.Tick(kFixedStep);
        session.SetDirection(0, 0, 0);
        const auto snapshot = SnapshotFromJson(SnapshotToJson(session, 1));
        Check(chef.facing == face && snapshot.players[0].facing == face,
              "Release and snapshot must preserve all four facings");
    }
    const float start = chef.position.x;
    session.SetDirection(0, 1, 0, true);
    Advance(session, .2f);
    Check(chef.position.x - start > kPlayerSpeed * .3f && chef.stamina < kStaminaSeconds,
          "Sprint must run faster and consume stamina");
    const float paused = chef.stamina;
    session.SetPaused(0, true);
    Advance(session, .5f);
    Check(chef.stamina == paused && chef.facing == Facing::Right, "Pause freezes stamina and heading");
    session.SetPaused(0, false);
    // 在横向通道来回跑，避免顶墙造成体力不消耗。
    for (int i = 0; i < 10; ++i) {
        session.SetDirection(0, i%2 ? 1.f : -1.f, 0, true);
        Advance(session, .25f);
    }
    Check(chef.exhausted && chef.stamina < .3f, "Empty stamina limits sustained sprint");
    session.SetDirection(0, 0, 0);
    Advance(session, 4.f);
    Check(!chef.exhausted && chef.stamina == kStaminaSeconds, "Stopping must restore stamina");
    MoveTo(session, {550, 450});
    session.SetDirection(0, 0, 1, true);
    Advance(session, .4f);
    Check(chef.facing == Facing::Up && chef.position.y <= 459.f, "Sprint cannot cross a counter");
}

void TestHandoffAndPlating() {
    GameSession session(LevelId::SunnyKitchen, 2);
    session.SetConnected(1, true);
    session.SetReady(0, true);
    session.SetReady(1, true);
    Check(session.StartGame(0).accepted, "Start two-chef station test");
    auto use = [&](int seat, int id) {
        const Station* current = NearestStation(session.players()[seat], session.stations());
        if (!current || current->id != id)
            Check(FollowRoute(session, id, seat), "Cannot reach handoff station " + std::to_string(id));
        return session.Interact(seat);
    };
    const auto& host = session.players()[0].held_item;
    const auto& guest = session.players()[1].held_item;
    Check(use(0, 1).accepted && use(0, 15).accepted && !host, "Host stages raw pork");
    Check(use(1, 4).accepted && use(1, 15).accepted && guest && guest->kind == ItemKind::Food &&
          guest->ingredient == Ingredient::PorkChop, "Guest swaps empty plate for host ingredient");
    const auto snap = SnapshotFromJson(SnapshotToJson(session, 123));
    const auto* slot = NearestStation(snap.players[0], snap.stations);
    Check(slot && slot->item && slot->item->kind == ItemKind::Plate, "Snapshot preserves swapped plate");
    Check(use(0, 15).accepted && host && host->kind == ItemKind::Plate, "Other chef can collect plate");
    Check(use(1, 1).accepted && !guest, "Guest can put the untouched pork back");
    Check(!use(1, 15).accepted && !guest, "An empty slot does not duplicate the plate");
    Check(use(1, 1).accepted && guest, "Retrieve new pork");
    Check(use(0, 4).accepted && !host, "Empty plate can be returned");
    Check(use(1, 5).accepted && !guest, "Guest starts chopping");
    Check(use(0, 2).accepted && !use(0, 5).accepted && host && host->ingredient == Ingredient::Greens,
          "Occupied board must leave the second ingredient in hand");
    Check(use(0, 13).accepted && !host, "Occupied board has a nearby buffer");
    Advance(session, kCutSeconds);
    Check(use(1, 5).accepted && guest && guest->chopped, "Chopped item retains state");
    Check(!use(1, 1).accepted && guest && guest->chopped, "Do not return cut food to the raw supply");
    Check(use(1, 6).accepted && !guest, "Put pork on the stove");
    Check(use(0, 17).accepted && use(0, 16).accepted && !host, "Stage a clean plate near stoves");
    Check(use(0, 16).accepted && host && host->foods.empty(), "Retrieve clean plate");
    const Station* stove = NearestStation(session.players()[1], session.stations());
    Check(stove && stove->item && stove->elapsed < kBurnSeconds, "Prepared food should be reachable");
    Advance(session, std::max(0.f, kCookSeconds - stove->elapsed) + .1f);
    Check(use(0, 6).accepted && host && RecipeBook::Matches(*host, RecipeId::BraisedChop) &&
          !stove->item && stove->elapsed == 0, "A held plate collects a cooked item directly");
    Check(!use(0, 17).accepted && host && host->foods.size() == 1, "A loaded plate cannot be returned");
    Check(use(0, 16).accepted && use(1, 16).accepted && guest &&
          RecipeBook::Matches(*guest, RecipeId::BraisedChop), "Plated dish survives handoff");
    Check(use(1, 9).accepted && !guest && session.score() == 100, "Teammate can serve exactly once");
}

// 不交付任何菜品，等待两轮超时后，补单应已越过原始序列的结尾。
void TestOrderSequenceCycles() {
    const KitchenLevel level = BuildLevel(LevelId::SunnyKitchen);
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    const size_t capacity = static_cast<size_t>(level.max_orders);
    for (int round = 0; round < 2; ++round) {
        Advance(session, level.order_seconds + 1.0F);
        Check(session.orders().size() == capacity, "Expired orders must be replenished from cycled sequence");
    }
    const uint64_t newest = session.orders().back().id;
    Check(newest > level.order_sequence.size(),
          "Order sequence must cycle so a long level never runs out of orders");
    Check(session.phase() == Phase::Playing, "Order expiry must not end the level early");
}

// 本机回环仍使用真实 TCP。用临时端口隔离并行执行的测试，避免依赖外部设备或固定端口。
void TestLanTransport() {
    RoomController room(LevelId::SunnyKitchen, true);
    LanTransport host;
    std::mutex errors_mutex;
    std::string error;
    auto report = [&](const std::string& text) {
        std::lock_guard<std::mutex> lock(errors_mutex);
        error = text;
    };
    const bool started = host.StartHost(
        0,
        [&](const std::string& name, const std::string& token) { return room.Join(name, token); },
        [&](int id, const Command& command) {
            const ActionResult result = room.Apply(id, command);
            return Json{{"protocol", kProtocolVersion}, {"type", "ack"}, {"accepted", result.accepted},
                        {"message", result.message}, {"sequence", command.sequence}};
        },
        [&](int id) { room.MarkConnected(id, false); },
        [&] { return room.SnapshotMessage(); }, report);
    const uint16_t port = host.BoundPort();
    Check(started && port != 0, "Loopback host should bind an ephemeral LAN test port");
    LanTransport client;
    std::mutex messages_mutex;
    std::vector<Json> messages;
    client.StartClient("127.0.0.1", port, "", "测试伙伴",
                       [&](const Json& value) {
                           std::lock_guard<std::mutex> lock(messages_mutex);
                           messages.push_back(value);
                       }, report);
    bool joined = false;
    std::string token;
    for (int wait = 0; wait < 200 && !joined; ++wait) {
        host.BroadcastSnapshots();
        {
            std::lock_guard<std::mutex> lock(messages_mutex);
            for (const Json& value : messages) {
                if (value.value("type", "") == "join_ok") {
                    joined = true;
                    token = value.at("token").get<std::string>();
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Check(joined && !token.empty(), "TCP client must join and receive reconnect token");
    client.SendCommand({"ready", 1, 0, 0, true});
    bool acknowledged = false;
    for (int wait = 0; wait < 200 && !acknowledged; ++wait) {
        // 在锁外休眠，为接收线程留出写入确认消息的机会。
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::lock_guard<std::mutex> lock(messages_mutex);
        for (const Json& value : messages) {
            acknowledged = acknowledged || (value.value("type", "") == "ack" &&
                                            value.value("accepted", false));
        }
    }
    Check(acknowledged, "LAN command must receive an authoritative acknowledgement");
    Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted &&
          room.Apply(0, {"start", 2, 0, 0, false}).accepted, "Start real loopback match");
    client.SendCommand({"move", 2, 1, 0, true});
    bool saw_sprint = false;
    for (int i = 0; i < 100 && !saw_sprint; ++i) {
        room.Tick(kFixedStep);
        host.BroadcastSnapshots();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::lock_guard<std::mutex> lock(messages_mutex);
        for (const auto& value : messages) {
            if (value.value("type", "") != "snapshot") continue;
            const auto state = SnapshotFromJson(value.at("snapshot"));
            const auto& partner = state.players[1];
            if (partner.facing == Facing::Right && partner.stamina < kStaminaSeconds) saw_sprint = true;
        }
    }
    Check(saw_sprint, "TCP snapshot must report actual guest facing and sprint cost");
    client.Stop();
    // 等待房主实际观察到离线再发起重连，避免被误判为同时登录两个客户端。
    bool host_saw_disconnect = false;
    for (int wait = 0; wait < 200 && !host_saw_disconnect; ++wait) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const GameSnapshot state = room.Snapshot();
        host_saw_disconnect = state.players.size() > 1 && !state.players[1].connected;
    }
    Check(host_saw_disconnect, "Host must observe the dropped client before a token reconnect");
    LanTransport reconnected;
    std::atomic<bool> restored{false};
    reconnected.StartClient("127.0.0.1", port, token, "测试伙伴",
                            [&](const Json& value) {
                                if (value.value("type", "") == "join_ok") restored = true;
                            }, report);
    for (int wait = 0; wait < 200 && !restored.load(); ++wait) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Check(restored.load(), "A disconnected client must rejoin using saved token");
    reconnected.Stop();
    host.Stop();
}

}  // namespace

int main() {
    // 统一登记无参测试函数，第一项失败时保留失败点之前的所有成功输出。
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"Station targeting and snapshot agreement", TestStationTargeting},
        {"Routes to every station on both maps", TestRoutesToStations},
        {"Island combination and order priority", TestIslandCombinationAndOrderPriority},
        {"Recipes and complete delivery", TestRecipesAndDelivery},
        {"Campus missions, one-time bonuses and reset", TestCampusMissions},
        {"Hands, processing, pause, burn and finish", TestHandsProcessingBurnAndRestart},
        {"Collisions and invalid input", TestCollisionsAndInvalidInput},
        {"Four facings, sprint, recovery and collision", TestChefMovement},
        {"Two-chef handoff, exchange, returns and direct plating", TestHandoffAndPlating},
        {"Order sequence cycling", TestOrderSequenceCycles},
        {"Protocol and concurrency", TestProtocolAndRoomConcurrency},
        {"Loopback LAN and reconnect", TestLanTransport},
    };
    try {
        for (const auto& [name, test] : tests) {
            test();
            std::cout << "[PASS] " << name << '\n';
        }
        std::cout << assertions << " assertions passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
