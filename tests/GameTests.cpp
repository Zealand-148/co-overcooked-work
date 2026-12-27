#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "core/GameSession.h"
#include "net/LanTransport.h"

namespace kitchen {
namespace {

// 每个 Check 对应一条规则，失败时由 RunGameTests 统一报告。
int assertions = 0;

void Check(bool condition, const std::string& message) {
  ++assertions;
  if (!condition) {
    throw std::runtime_error(message);
  }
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
  for (int i = 0; i < steps; ++i) {
    session.Tick(seconds / static_cast<float>(steps));
  }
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
  throw std::runtime_error(
      "Navigation could not reach requested test waypoint");
}

// 重载让测试既能指定单个点，也能按顺序经过多个拐点绕开障碍。
void MoveTo(GameSession& session, const Vec2& waypoint) {
  MoveTo(session, waypoint.x, waypoint.y);
}

void MoveTo(GameSession& session, std::initializer_list<Vec2> waypoints) {
  for (const Vec2& waypoint : waypoints) {
    MoveTo(session, waypoint.x, waypoint.y);
  }
}

const Player& PlayerState(GameSession& session) {
  return session.players().at(0);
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
  const Station* target =
      NearestStation(snapshot.players[0], snapshot.stations);
  Check(
      target && target->type == StationType::PorkChopSource &&
          session.Interact(0).accepted &&
          PlayerState(session).held_item->ingredient == Ingredient::PorkChop,
      "The highlighted snapshot station must agree with authoritative pickup");

  Player probe;
  const std::vector<Station> isolated{stations.front()};
  const Station& source = isolated.front();
  probe.position = {source.center.x + source.half_size.x + kInteractRange,
                    source.center.y};
  Check(NearestStation(probe, isolated) == &source,
        "The exact station edge range must be inclusive");
  probe.position.x += 1.0F;
  Check(!NearestStation(probe, isolated),
        "One step beyond the usable area must release selection");
  probe.position = {source.center.x + source.half_size.x + 32.0F,
                    source.center.y + source.half_size.y + 32.0F};
  Check(!NearestStation(probe, isolated),
        "A diagonal corner must respect radial reach");

  // 人工构造等距工位，交换存储顺序后仍由编号确定同一目标。
  std::vector<Station> pair{stations[0], stations[1]};
  pair[1].center.x = pair[0].center.x + 120.0F;
  probe.position = {pair[0].center.x + 60.0F, pair[0].center.y};
  Check(NearestStation(probe, pair) == &pair[0],
        "Station id resolves equal distance");
  std::swap(pair[0], pair[1]);
  Check(NearestStation(probe, pair) == &pair[1],
        "Selection must not rely on vector order");
  probe.connected = false;
  Check(!NearestStation(probe, pair),
        "Disconnected players cannot select a station");
}

// 用真实方向指令和 30 Hz 时间步跟随折点。允许距折点 3 单位切换方向，
// 既不传送到目标，也不在测试里越过碰撞判定。
bool FollowRoute(GameSession& session, int station_id, int seat = 0) {
  const auto& player = session.players().at(seat);
  const auto route = RouteToStation(session.level(), player, station_id);
  if (route.empty()) {
    return false;
  }
  Vec2 previous = player.position;
  for (const Vec2& waypoint : route) {
    // 两坐标中必须恰有一个变化，排除斜穿障碍或重复起点。
    if ((previous.x == waypoint.x) == (previous.y == waypoint.y)) {
      return false;
    }
    previous = waypoint;
    int frames = 0;
    while (DistanceSquared(player.position, waypoint) > 3.0F * 3.0F) {
      if (++frames > 300) {
        return false;  // 超过横穿整张地图的时间，说明卡在障碍旁。
      }
      const float distance =
          std::sqrt(DistanceSquared(player.position, waypoint));
      const float braking = std::max(14.f, distance);
      session.SetDirection(seat, (waypoint.x - player.position.x) / braking,
                           (waypoint.y - player.position.y) / braking);
      session.Tick(kFixedStep);
      if (!IsWalkable(session.level(), player.position)) {
        return false;
      }
    }
  }
  session.SetDirection(seat, 0.0F, 0.0F);
  const Station* arrived = NearestStation(player, session.stations());
  if (!arrived || arrived->id != station_id) {
    std::cerr << "Wrong destination at " << player.position.x << ","
              << player.position.y << std::endl;
  }
  return arrived && arrived->id == station_id &&
         RouteToStation(session.level(), player, station_id).empty();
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
            tour.level().name + " could not walk to station #" +
                std::to_string(station.id));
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
  MoveTo(session, {{267, 450}, {267, 469}});
  Check(FollowRoute(session, 1),
        "A player hugging the top row must still reach the pork box");
}

ActionResult Visit(GameSession& s, int id, int seat = 0) {
  const auto* near = NearestStation(s.players()[seat], s.stations());
  if ((!near || near->id != id) && !FollowRoute(s, id, seat)) {
    throw std::runtime_error("Route failed at #" + std::to_string(id) +
                             " remaining " +
                             std::to_string(s.remaining_seconds()));
  }
  return s.Interact(seat);
}

void Use(GameSession& s, int id, int seat = 0) {
  const auto action = Visit(s, id, seat);
  Check(action.accepted,
        "Station #" + std::to_string(id) + ": " + action.message);
}

void Cook(GameSession& s, int source) {
  Use(s, source);
  Use(s, 5);
  Advance(s, kCutSeconds + .1f);
  Use(s, 5);
  Check(PlayerState(s).held_item->ingredient == Ingredient::Tenderized,
        "Cutting must change ingredient state");
  Use(s, 6);
  for (int frame = 0; frame < 120; ++frame) {
    s.Tick(kFixedStep);
  }
  Use(s, 6);
  Check(PlayerState(s).held_item->ingredient == Ingredient::CookedChop,
        "Heat must finish at 4 seconds");
}

// 走完学苑食堂的取料、加工、装盘和出餐路径，检查一次交付只更改一张订单。
void TestRecipesAndDelivery() {
  GameSession session(LevelId::SunnyKitchen, 1);
  Check(!session.Interact(0).accepted, "Lobby interaction must be rejected");
  Check(session.StartGame(0).accepted, "Single player starts without network");
  const std::size_t order_capacity =
      static_cast<std::size_t>(BuildLevel(LevelId::SunnyKitchen).max_orders);
  Check(session.orders().empty(), "The order rail must start empty");
  for (std::size_t i = 0; i < order_capacity; ++i) {
    Use(session, 19);
  }
  Check(session.orders().size() == order_capacity &&
            !Visit(session, 19).accepted && session.next_customer() == 4,
        "Full counter must leave the next customer in line");
  Use(session, 4);
  Use(session, 8);
  Cook(session, 1);
  Check(FollowRoute(session, 8), "Must reach assembly");
  const ActionResult combined = session.Interact(0);
  Check(combined.accepted && combined.message.find(
                                 RecipeBook::Get(RecipeId::BraisedChop).name) !=
                                 std::string::npos,
        "Assembly feedback must name the plate now held by the player");
  Check(RecipeBook::Matches(*PlayerState(session).held_item,
                            RecipeId::BraisedChop),
        "Plate should exactly match braised pork chop");
  Use(session, 9);
  Check(session.revenue() == 12 && !PlayerState(session).held_item.has_value(),
        "Delivery charges the menu price exactly once and releases held plate");
  Check(session.orders().size() == order_capacity - 1 &&
            session.orders()[0].id == 2,
        "Delivery cannot automatically take a waiting customer's order");
  Use(session, 19);
  Check(
      !session.mission_completed() &&
          session.orders().back().recipe == RecipeId::OilNoodles,
      "Manual refill should admit the next customer without a mission reward");

  const Item plate = [] {
    Item item = Item::Plate();
    item.foods.push_back(Item::Food(Ingredient::PorkChop));
    return item;
  }();
  Check(!RecipeBook::Matches(plate, RecipeId::BraisedChop),
        "Raw food cannot match prepared recipe");
  Check(!RecipeBook::Matches(plate, RecipeId::OilNoodles),
        "Wrong ingredient cannot match recipe");
  Check(!RecipeBook::Matches(plate, RecipeId::AlumniCombo),
        "Missing second ingredient cannot match");
  const auto& recipes = RecipeBook::All();
  Check(recipes.size() == 12, "All twelve campus dishes should be registered");
  Check(recipes[2].required_foods.size() == 3,
        "Alumni combo must combine three ingredients");
  Item noodles = Item::Plate();
  noodles.foods = RecipeBook::Get(RecipeId::OilNoodles).required_foods;
  Check(noodles.foods.size() == 1 &&
            noodles.foods[0].ingredient == Ingredient::OilNoodles &&
            RecipeBook::Matches(noodles, RecipeId::OilNoodles) &&
            !RecipeBook::Matches(noodles, RecipeId::NanchangNoodles),
        "Oil noodles need prepared dough, Nanchang noodles also need greens");
  CheckInvalid([] { RecipeBook::Get(static_cast<RecipeId>(999)); },
               "An unknown recipe must not default to braised pork chop");
}

// 沿真实地图投料。未完成时试取、同步快照，完成时再取。
void ProcessAt(GameSession& s, int id, float seconds) {
  Use(s, id);
  const auto& player = PlayerState(s);
  const auto* station = NearestStation(player, s.stations());
  Check(station->IsProcessing() && !s.Interact(0).accepted,
        "Process cannot be interrupted");
  const auto snapshot = SnapshotFromJson(SnapshotToJson(s, 42));
  Check(NearestStation(snapshot.players[0], snapshot.stations)->IsProcessing(),
        "Sync process");
  const int steps = int(std::round(seconds / kFixedStep));
  for (int frame = 0; frame < steps - 1; ++frame) {
    s.Tick(kFixedStep);
  }
  Check(station->IsProcessing(), "Finishing early");
  s.Tick(kFixedStep);
  Check(
      !station->IsProcessing() && station->portions > 0 && ValidBatch(*station),
      "Finish on time");
  Use(s, id);
}

void TestIslandCombination() {
  using I = Ingredient;
  using R = RecipeId;
  GameSession s(LevelId::IslandKitchen);
  s.StartGame(0);
  for (int i = 0; i < 4; ++i) {
    Use(s, 19);
  }
  Use(s, 34);
  Check(!Visit(s, 39).accepted, "Wings need scoring");
  ProcessAt(s, 11, 2.5f);
  ProcessAt(s, 39, 5);
  Check(!Visit(s, 9).accepted &&
            PlayerState(s).held_item->ingredient == I::FriedWing,
        "Season wings first");
  ProcessAt(s, 33, 1.5f);
  Use(s, 8);
  Use(s, 4);
  Use(s, 8);
  Use(s, 9);
  Check(s.revenue() == 13, "Wing sale");
  Use(s, 35);
  ProcessAt(s, 11, 2.5f);
  ProcessAt(s, 39, 5);
  Check(!Visit(s, 33).accepted, "Ribs cannot use wing seasoning");
  ProcessAt(s, 40, 4);
  Use(s, 8);
  Use(s, 4);
  Use(s, 8);
  Use(s, 9);
  Check(s.revenue() == 27, "Ribs sale");
  Use(s, 36);
  Use(s, 26);
  Use(s, 37);
  ProcessAt(s, 26, 2);
  Use(s, 38);
  Advance(s, 14);
  Use(s, 38);
  Check(PlayerState(s).held_item->ingredient == I::SteamedEgg,
        "Steamer keeps warm");
  ProcessAt(s, 33, 1);
  Use(s, 8);
  Use(s, 4);
  Use(s, 8);
  Check(RecipeBook::Matches(*PlayerState(s).held_item, R::SoyEgg),
        "Soy dressing completes egg");
  Use(s, 9);
  Check(s.revenue() == 39, "Steamed egg sale");

  GameSession t(LevelId::SunnyKitchen);
  t.StartGame(0);
  Use(t, 19);
  Use(t, 19);
  Use(t, 35);
  ProcessAt(t, 26, 1.5f);
  Use(t, 24);
  Advance(t, 12);
  auto state = SnapshotFromJson(SnapshotToJson(t, 1));
  auto* wok = NearestStation(state.players[0], state.stations);
  Check(!wok->IsProcessing() && wok->elapsed == 0 &&
            MissingInput(wok->type, wok->item->ingredient) == I::TomatoChunks,
        "Wait for tomato without heating");
  Use(t, 1);
  Check(!Visit(t, 24).accepted &&
            PlayerState(t).held_item->ingredient == I::PorkChop,
        "No wrong pairs");
  Use(t, 1);
  Use(t, 34);
  ProcessAt(t, 5, 2.5f);
  ProcessAt(t, 24, 4.5f);
  Use(t, 8);
  Use(t, 4);
  Use(t, 8);
  Use(t, 9);
  Check(t.revenue() == 9, "Tomato sale");
  Use(t, 19);
  Use(t, 19);
  Use(t, 3);
  ProcessAt(t, 5, 2.5f);
  ProcessAt(t, 14, 6);
  Check(!Visit(t, 9).accepted, "Boiled noodles still need oil");
  ProcessAt(t, 33, 2);
  Use(t, 8);
  Use(t, 4);
  Use(t, 8);
  Use(t, 9);
  Check(t.revenue() == 17, "Oil noodle sale");
}

ActionResult ServeMissionDish(GameSession& s) {
  const bool sunny = s.level().id == LevelId::SunnyKitchen;
  if (sunny) {
    Use(s, 36);
    Use(s, 37);
  } else {
    Use(s, 3);
    ProcessAt(s, 5, 2.5f);
    ProcessAt(s, 14, 6);
    Use(s, 24);
  }
  Use(s, 2);
  ProcessAt(s, 5, 2.5f);
  ProcessAt(s, 14, 3);
  if (sunny) {
    Use(s, 10);
    Use(s, 17);
    Use(s, 10);
    Use(s, 37);
    const auto snap = SnapshotFromJson(SnapshotToJson(s, 1));
    Check(NearestStation(snap.players[0], snap.stations)->portions == 2 &&
              !RecipeBook::Matches(*PlayerState(s).held_item,
                                   RecipeId::AlumniCombo),
          "Two spare rice portions, partial plate");
    Use(s, 10);
    Cook(s, 1);
    Use(s, 10);
  } else {
    ProcessAt(s, 24, 5);
    Use(s, 10);
    Use(s, 17);
    Use(s, 10);
  }
  Check(
      RecipeBook::Matches(*PlayerState(s).held_item, s.level().mission_recipe),
      "Mission dish");
  return Visit(s, 9);
}

void TestCampusMissions() {
  for (auto id : {LevelId::SunnyKitchen, LevelId::IslandKitchen}) {
    GameSession s(id);
    s.StartGame(0);
    const auto mission = s.level().mission_recipe;
    const int price = RecipeBook::Get(mission).price;
    for (int i = 0; i < s.level().max_orders; ++i) {
      Use(s, 19);
    }
    Check(!s.mission_completed() && s.orders()[2].recipe == mission &&
              s.orders()[2].initial_seconds == 95,
          "Mission starts pending");
    const auto sale = ServeMissionDish(s);
    const auto snap = SnapshotFromJson(SnapshotToJson(s, 1));
    Check(sale.accepted && snap.mission_completed &&
              snap.revenue == price + kMissionBonus,
          "Mission payment and subsidy shared");
    // 清掉上一轮订单，交付奶茶和面包，再接一张任务单。
    if (id == LevelId::SunnyKitchen) {
      Use(s, 19);
      while (s.orders().size() > 1) {
        Advance(s, 1);
      }
    } else {
      while (!s.orders().empty()) {
        Advance(s, 1);
      }
    }
    Use(s, 19);
    Use(s, 19);
    if (id == LevelId::SunnyKitchen) {
      Use(s, 3);
      ProcessAt(s, 5, 2.5f);
      ProcessAt(s, 14, 6);
      ProcessAt(s, 33, 2);
      Use(s, 8);
      Use(s, 4);
      Use(s, 8);
      Use(s, 9);
    }
    Use(s, 20);
    ProcessAt(s, 21, 3);
    Use(s, 9);
    Use(s, 3);
    ProcessAt(s, 22, 5);
    Use(s, 8);
    Use(s, 4);
    Use(s, 8);
    Use(s, 9);
    if (id == LevelId::IslandKitchen) {
      Use(s, 19);
      Use(s, 19);
      Use(s, 20);
      ProcessAt(s, 21, 3);
      Use(s, 8);
      Use(s, 4);
      Use(s, 8);
      Use(s, 8);
      Use(s, 3);
      ProcessAt(s, 22, 5);
      Use(s, 8);
      Use(s, 9);
    } else {
      Use(s, 37);
      Use(s, 12);
      Use(s, 37);
      Use(s, 15);
      Check(!Visit(s, 37).accepted, "Rice batch exhausted");
    }
    for (int i = 0; i < 3; ++i) {
      Use(s, 19);
    }
    const int before = s.revenue();
    Check(ServeMissionDish(s).accepted && s.revenue() == before + price,
          "Only one subsidy");
    s.Reset();
    Check(!s.mission_completed() && !s.revenue() && s.orders().empty(),
          "Reset campus mission");
  }
}

// 反复点按加工台时不应取回半成品，暂停后各类计时与位置也必须保持不动。
void TestHandsProcessingBurnAndRestart() {
  GameSession session(LevelId::SunnyKitchen, 1);
  session.StartGame(0);
  Use(session, 19);
  Use(session, 1);
  const Item original = *PlayerState(session).held_item;
  const int revenue = session.revenue();
  Check(session.Interact(0).accepted && !PlayerState(session).held_item,
        "Can return untouched pork");
  Check(session.Interact(0).accepted, "Can fetch pork again");
  MoveTo(session, {220, 450});
  Check(session.Interact(0).code == RejectCode::HandsFull,
        "Cannot return pork to a greens crate");
  Check(PlayerState(session).held_item->ingredient == original.ingredient &&
            session.revenue() == revenue,
        "Rejected command cannot mutate hand or revenue");
  MoveTo(session, {780, 450});
  Check(session.Interact(0).code == RejectCode::NeedsFood,
        "Heating must require prior chopping");
  Check(PlayerState(session).held_item.has_value(),
        "Invalid stove operation cannot consume food");
  MoveTo(session, {560, 450});
  session.Interact(0);
  Advance(session, 1.0F);
  const Station* board =
      NearestStation(PlayerState(session), session.stations());
  Check(board && board->IsProcessing() &&
            session.Interact(0).code == RejectCode::NotReady &&
            !PlayerState(session).held_item && board->elapsed > 0.9F,
        "An accidental second tap must keep the chopping progress");
  Advance(session, 1.6F);
  Check(session.Interact(0).accepted,
        "Chopping should finish without restarting the timer");
  MoveTo(session, {780, 450});
  session.Interact(0);
  Advance(session, 3.0F);
  const Station* stove =
      NearestStation(PlayerState(session), session.stations());
  Check(stove && stove->type == StationType::Stove && stove->IsProcessing() &&
            session.Interact(0).code == RejectCode::NotReady &&
            stove->elapsed > 2.9F,
        "An accidental second tap must keep the cooking progress");
  session.SetPaused(0, true);
  const float level_time = session.remaining_seconds();
  const float order_time = session.orders().at(0).remaining_seconds;
  // 工位编号和容器下标不同。直接使用选中的炉灶，避免误读闲置切配台的 0 秒。
  const float processing_time = stove->elapsed;
  const Vec2 position = PlayerState(session).position;
  session.Tick(20.0F);
  Check(session.remaining_seconds() == level_time &&
            session.orders().at(0).remaining_seconds == order_time,
        "Pause must freeze level and order timers");
  Check(stove->elapsed == processing_time &&
            PlayerState(session).position.x == position.x,
        "Pause must freeze processing and player position");
  Check(
      !session.Interact(0).accepted && !session.SetDirection(0, 1, 0).accepted,
      "Pause must reject gameplay actions without side effects");
  session.SetPaused(0, false);
  // 一次 Tick 同时跨过熟、焦两个节点，最终必须能取出焦菜。
  session.Tick(kBurnSeconds - processing_time);
  session.Interact(0);
  Check(PlayerState(session).held_item->IsBurnt(),
        "Food left after cooking must burn");
  const ActionResult burnt = Visit(session, 9);
  Check(!burnt.accepted && burnt.message.find("回收桶") != std::string::npos &&
            session.revenue() == 0,
        "Burnt food must direct the player to trash without scoring");
  Check(
      Visit(session, 7).accepted && !PlayerState(session).held_item.has_value(),
      "Trash must clear burnt items");
  session.SetPaused(0, true);
  session.StartGame(0);
  Check(session.phase() == Phase::Paused,
        "Game cannot be silently restarted as if it began");
  session.SetPaused(0, false);
  Advance(session, 180.0F);
  Check(session.phase() == Phase::Finished && !session.won(),
        "Level must finish with pass/fail result");
}

// 分别迎面撞工位和中央墙体，再喂入非有限值、越界席位，验证边界保护。
void TestCollisionsAndInvalidInput() {
  GameSession session(LevelId::SunnyKitchen, 1);
  session.StartGame(0);
  MoveTo(session, {560, 450});
  session.SetDirection(0, 0.0F, 1.0F);
  Advance(session, 1.0F);
  Check(PlayerState(session).position.y <= 470.01F,
        "Station collision must block crossing");
  MoveTo(session, {390, 450});
  MoveTo(session, {560, 390});
  session.SetDirection(0, 0.0F, -1.0F);
  Advance(session, 1.0F);
  Check(PlayerState(session).position.y >= 343.9F,
        "Wall collision must block crossing");
  session.SetDirection(0, std::numeric_limits<float>::quiet_NaN(),
                       std::numeric_limits<float>::infinity());
  session.SetDirection(0, 100.0F, 100.0F);
  Advance(session, 0.1F);
  Check(std::isfinite(PlayerState(session).position.x) &&
            std::isfinite(PlayerState(session).position.y),
        "Non-finite and oversized input cannot produce corrupt position");
  Check(!session.Interact(99).accepted, "Invalid player ID must be rejected");
  session.Reset();
  Check(session.revenue() == 0 && session.orders().empty() &&
            session.phase() == Phase::Lobby,
        "Restart must reset revenue, orders and phase");
  Check(session.stations().size() ==
            BuildLevel(LevelId::SunnyKitchen).stations.size(),
        "Restart must restore every workstation");
}

// 先验证正常快照往返，再每次仅改动一个字段，保证失败原因可以定位。
void TestProtocolAndRoomConcurrency() {
  GameSession session(LevelId::IslandKitchen, 1);
  session.StartGame(0);
  Use(session, 19);
  Use(session, 19);
  session.Tick(0.1F);
  const GameSnapshot snapshot = SnapshotFromJson(SnapshotToJson(session, 4));
  Check(snapshot.level_id == LevelId::IslandKitchen &&
            snapshot.players.size() == 1,
        "Snapshot round-trip preserves level and players");
  Check(snapshot.stations.size() ==
            BuildLevel(LevelId::IslandKitchen).stations.size(),
        "Snapshot preserves distinct second-map station layout");
  CheckInvalid([] { DecodeMessage("{broken"); },
               "Malformed JSON must be rejected");
  CheckInvalid([] { DecodeMessage("[]"); },
               "Non-object packet must be rejected");
  CheckInvalid([] { DecodeMessage("{\"protocol\":999,\"type\":\"join\"}"); },
               "Unknown protocol must be rejected");
  CheckInvalid([] { DecodeMessage(R"({"protocol":1,"type":"join"})"); },
               "Version one clients cannot interpret the new campus dishes");
  CheckInvalid([] { DecodeMessage(R"({"type":"join"})"); },
               "An unversioned client cannot assume a compatible recipe table");
  Json too_large = {{"protocol", kProtocolVersion},
                    {"type", "join"},
                    {"data", std::string(kMaxPacketBytes + 1, 'x')}};
  CheckInvalid([&] { EncodeMessage(too_large); },
               "Oversized packet must be rejected");
  const std::string deep = "{\"protocol\":3,\"type\":\"join\",\"data\":" +
                           std::string(kMaxJsonNestingDepth + 1, '[') +
                           std::string(kMaxJsonNestingDepth + 1, ']') + "}";
  CheckInvalid(
      [&] { DecodeMessage(deep); },
      "Excessively nested JSON must be rejected instead of exhausting the "
      "stack");
  Json brackets = {{"protocol", kProtocolVersion},
                   {"type", "join"},
                   {"name", std::string(200, '[')}};
  const Json parsed_brackets = DecodeMessage(EncodeMessage(brackets));
  Check(parsed_brackets.at("name") == brackets.at("name"),
        "Brackets inside JSON strings must not count toward nesting depth");
  Json command = CommandToJson({"interact", 1, 0, 0, false});
  command["x"] = std::numeric_limits<float>::quiet_NaN();
  CheckInvalid([&] { CommandFromJson(command); },
               "NaN input must be rejected by finite-number checks");

  command["x"] = 0.0F;
  command["sequence"] = -1;
  CheckInvalid([&] { CommandFromJson(command); },
               "A negative sequence must not wrap into an unsigned command id");

  // 玩家下标、碰撞盒、计时器都直接驱动界面，应在反序列化阶段拒绝失真的快照。
  const Json baseline = SnapshotToJson(session, 4);
  Check(kProtocolVersion == 7 && !snapshot.mission_completed &&
            snapshot.orders.at(1).recipe == RecipeId::SweetRibs,
        "Protocol seven must carry campus dishes, daily menu and a pending "
        "mission");
  CheckInvalid([] { DecodeMessage(R"({"protocol":2,"type":"join"})"); },
               "V2 cannot infer new counters");
  CheckInvalid([] { DecodeMessage(R"({"protocol":3,"type":"join"})"); },
               "V3 cannot interpret orders");
  CheckInvalid([] { DecodeMessage(R"({"protocol":5,"type":"join"})"); },
               "Reject old island layouts");
  CheckInvalid([] { DecodeMessage(R"({"protocol":6,"type":"join"})"); },
               "Reject ring layouts");
  CheckInvalid([] { DecodeMessage(R"({"protocol":4,"type":"join"})"); },
               "V4 cannot infer the daily menu");
  for (const auto& key : {"second", "portions", "elapsed"}) {
    Json invalid = baseline;
    invalid["stations"][0][key] = 3;
    CheckInvalid([&] { SnapshotFromJson(invalid); },
                 "Cannot process food at a supply");
  }
  Json bad_queue = baseline;
  bad_queue["next_customer"] = 2;
  CheckInvalid([&] { SnapshotFromJson(bad_queue); },
               "Waiting customers cannot have active tickets");
  Json bad_player = baseline;
  bad_player["players"][0]["facing"] = 4;
  CheckInvalid([&] { SnapshotFromJson(bad_player); },
               "Reject out-of-bounds chef frame");
  bad_player = baseline;
  bad_player["players"][0]["stamina"] = -1;
  CheckInvalid([&] { SnapshotFromJson(bad_player); }, "Reject invalid stamina");
  Json bad_mission = baseline;
  bad_mission.erase("mission_completed");
  CheckInvalid([&] { SnapshotFromJson(bad_mission); },
               "The mission flag is required");
  bad_mission["mission_completed"] = 1;
  CheckInvalid([&] { SnapshotFromJson(bad_mission); },
               "The mission flag must be a boolean");
  bad_mission["mission_completed"] = true;
  CheckInvalid([&] { SnapshotFromJson(bad_mission); },
               "Zero points cannot cover the mission reward");
  bad_mission["revenue"] = 15;
  bad_mission["phase"] = static_cast<int>(Phase::Lobby);
  CheckInvalid([&] { SnapshotFromJson(bad_mission); },
               "Lobby snapshots cannot carry a completed mission");
  Json unknown_dish = baseline;
  unknown_dish["orders"][0]["recipe"] = 99;
  CheckInvalid([&] { SnapshotFromJson(unknown_dish); },
               "Reject ids beyond the eight supported dishes");
  Json duplicated_players = baseline;
  duplicated_players["players"][0]["id"] = 1;
  CheckInvalid([&] { SnapshotFromJson(duplicated_players); },
               "Snapshot must reject duplicate player ids");
  Json oversized_box = baseline;
  oversized_box["stations"][0]["hx"] = 999.0F;
  CheckInvalid([&] { SnapshotFromJson(oversized_box); },
               "Snapshot must reject tampered station hit box");
  Check(!baseline["orders"].empty() &&
            baseline["orders"][0]["initial"].get<float>() > 0.0F,
        "Playing snapshot must carry timed orders");
  Json reversed_timer = baseline;
  reversed_timer["orders"][0]["remaining"] = 500.0F;
  CheckInvalid([&] { SnapshotFromJson(reversed_timer); },
               "Snapshot must reject an order whose remaining time exceeds its "
               "initial time");
  Json negative_revenue = baseline;
  negative_revenue["revenue"] = -1;
  CheckInvalid([&] { SnapshotFromJson(negative_revenue); },
               "Snapshot must reject a negative revenue");
  Json zero_order_id = baseline;
  zero_order_id["orders"][0]["id"] = 0;
  CheckInvalid([&] { SnapshotFromJson(zero_order_id); },
               "Snapshot must reject a zero order id");
  Json duplicate_order_ids = baseline;
  duplicate_order_ids["orders"][0]["id"] = 1;
  duplicate_order_ids["orders"][1]["id"] = 1;
  CheckInvalid([&] { SnapshotFromJson(duplicate_order_ids); },
               "Snapshot must reject duplicate order ids");
  Json forged_target = baseline;
  forged_target["target"] = 1;
  CheckInvalid([&] { SnapshotFromJson(forged_target); },
               "Snapshot must reject a tampered target revenue");
  Json won_without_revenue = baseline;
  won_without_revenue["won"] = true;
  CheckInvalid([&] { SnapshotFromJson(won_without_revenue); },
               "Snapshot must reject a won flag that contradicts the revenue");
  Json overlong_remaining = baseline;
  overlong_remaining["remaining"] = 999.0F;
  CheckInvalid([&] { SnapshotFromJson(overlong_remaining); },
               "Snapshot must reject remaining time above the level duration");

  RoomController room(LevelId::SunnyKitchen, true);
  const JoinDecision guest = room.Join("伙伴", "");
  Check(guest.accepted, "A guest should join LAN room");
  Check(guest.last_sequence == 0,
        "A brand new guest starts with no consumed sequence");
  Check(!room.Join("伙伴", guest.token).accepted,
        "Connected token must reject duplicate sessions");
  Check(!room.Join("第二台", "").accepted,
        "Room must reject third concurrent player");
  Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted, "Host must ready");
  Check(room.Apply(1, {"ready", 2, 0, 0, true}).accepted, "Guest must ready");
  Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted,
        "Retransmitted ready is harmless");
  Check(!room.Apply(1, {"start", 3, 0, 0, false}).accepted,
        "Guest cannot force start");
  Check(room.Apply(0, {"start", 3, 0, 0, false}).accepted,
        "Both-ready room starts");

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
            room.Apply(worker, {"move", static_cast<uint64_t>(10 + index), 0.2F,
                                0.1F, false});
            const auto state = room.SnapshotMessage();
            if (state["type"] != "snapshot") {
              throw std::runtime_error("Invalid concurrent snapshot");
            }
          }
        }
      } catch (...) {
        failed = true;
      }
    });
  }
  for (auto& worker : workers) {
    worker.join();
  }
  Check(!failed && room.Snapshot().phase == Phase::Playing,
        "Concurrent commands and snapshots are safe");
  const uint64_t restart_before = room.Snapshot().revision;
  Check(room.Apply(0, {"restart", 4, 0, 0, false}).accepted,
        "Host must be able to restart from playing");
  const GameSnapshot restarted = room.Snapshot();
  Check(restarted.phase == Phase::Lobby && restarted.revision > restart_before,
        "Restart must publish a strictly newer revision so peers accept it");
  Check(restarted.players[1].connected,
        "A connected guest must keep its seat after restart");
  // 重开回到大厅，在线席位仍保留，后续命令序号必须高于并发段中已消费的序号。
  Check(room.Apply(0, {"ready", 1000, 0, 0, true}).accepted,
        "Host must ready again after restart");
  Check(room.Apply(1, {"ready", 1001, 0, 0, true}).accepted,
        "Guest must ready again after restart");
  Check(room.Apply(0, {"start", 1002, 0, 0, false}).accepted,
        "Room must start again after restart");
  Check(room.Snapshot().phase == Phase::Playing,
        "Restarted room must be playable again");
  room.MarkConnected(1, false);
  const GameSnapshot disconnected = room.Snapshot();
  Check(!disconnected.players[1].connected && disconnected.stations.size() > 0,
        "Disconnect state must be part of authoritative snapshot");
  Check(!room.Join("新伙伴", "").accepted,
        "An empty token must not replace a reserved guest");
  Check(room.Join("伙伴", guest.token).accepted,
        "Token must restore an offline seat");
  const JoinDecision resumed = room.Join("伙伴", guest.token);
  Check(!resumed.accepted,
        "A restored seat cannot be joined twice while still connected");
  room.MarkConnected(1, false);
  const JoinDecision restored = room.Join("伙伴", guest.token);
  Check(restored.accepted && restored.last_sequence == 1001,
        "Reconnect must report the seat's last consumed sequence so new "
        "commands are accepted");
  Check(room.Apply(1, {"move", 1003, 0.1F, 0.1F, false}).accepted,
        "Commands after reconnect must continue above the reported sequence");
  room.MarkConnected(1, false);
  for (int elapsed = 0; elapsed < 236; ++elapsed) {
    room.Tick(0.25F);
  }
  Check(room.Join("伙伴", guest.token).accepted,
        "Token must still restore the seat just before the 60 s retention "
        "period ends");
  room.MarkConnected(1, false);
  for (int elapsed = 0; elapsed < 260; ++elapsed) {
    room.Tick(0.25F);
  }
  Check(!room.Join("伙伴", guest.token).accepted,
        "Token must expire after reconnect retention period");
  Check(room.Apply(0, {"restart", 1004}).accepted &&
            !room.Join("伙伴", guest.token).accepted &&
            room.Join("新伙伴", "").accepted,
        "A restart must invalidate expired tokens and admit a fresh guest");
}

void TestChefMovement() {
  GameSession session(LevelId::SunnyKitchen);
  session.StartGame(0);
  const auto& chef = PlayerState(session);
  for (auto [x, y, face] : std::vector<std::tuple<float, float, Facing>>{
           {1.f, 0.f, Facing::Right},
           {-1.f, 0.f, Facing::Left},
           {0.f, 1.f, Facing::Up},
           {0.f, -1.f, Facing::Down}}) {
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
  Check(chef.position.x - start > kPlayerSpeed * .3f &&
            chef.stamina < kStaminaSeconds,
        "Sprint must run faster and consume stamina");
  const float paused = chef.stamina;
  session.SetPaused(0, true);
  Advance(session, .5f);
  Check(chef.stamina == paused && chef.facing == Facing::Right,
        "Pause freezes stamina and heading");
  session.SetPaused(0, false);
  // 在横向通道来回跑，避免顶墙造成体力不消耗。
  for (int i = 0; i < 10; ++i) {
    session.SetDirection(0, i % 2 ? 1.f : -1.f, 0, true);
    Advance(session, .25f);
  }
  Check(chef.exhausted && chef.stamina < .3f,
        "Empty stamina limits sustained sprint");
  session.SetDirection(0, 0, 0);
  Advance(session, 4.f);
  Check(!chef.exhausted && chef.stamina == kStaminaSeconds,
        "Stopping must restore stamina");
  MoveTo(session, {550, 450});
  session.SetDirection(0, 0, 1, true);
  Advance(session, .4f);
  Check(chef.facing == Facing::Up && chef.position.y <= 470.f,
        "Sprint cannot cross a counter");
}

void TestHandoffAndPlating() {
  GameSession session(LevelId::SunnyKitchen, 2);
  session.SetConnected(1, true);
  session.SetReady(0, true);
  session.SetReady(1, true);
  Check(session.StartGame(0).accepted, "Start two-chef station test");
  auto use = [&](int seat, int id) {
    const Station* current =
        NearestStation(session.players()[seat], session.stations());
    if (!current || current->id != id) {
      Check(FollowRoute(session, id, seat),
            "Cannot reach handoff station " + std::to_string(id));
    }
    return session.Interact(seat);
  };
  const auto& host = session.players()[0].held_item;
  const auto& guest = session.players()[1].held_item;
  Use(session, 19, 1);
  Check(use(0, 1).accepted && use(0, 15).accepted && !host,
        "Host stages raw pork");
  Check(use(1, 4).accepted && use(1, 15).accepted && guest &&
            guest->kind == ItemKind::Food &&
            guest->ingredient == Ingredient::PorkChop,
        "Guest swaps empty plate for host ingredient");
  const auto snap = SnapshotFromJson(SnapshotToJson(session, 123));
  const auto* slot = NearestStation(snap.players[0], snap.stations);
  Check(slot && slot->item && slot->item->kind == ItemKind::Plate,
        "Snapshot preserves swapped plate");
  Check(use(0, 15).accepted && host && host->kind == ItemKind::Plate,
        "Other chef can collect plate");
  Check(use(1, 1).accepted && !guest, "Guest can put the untouched pork back");
  Check(!use(1, 15).accepted && !guest,
        "An empty slot does not duplicate the plate");
  Check(use(1, 1).accepted && guest, "Retrieve new pork");
  Check(use(0, 4).accepted && !host, "Empty plate can be returned");
  Check(use(1, 5).accepted && !guest, "Guest starts chopping");
  Check(use(0, 2).accepted && !use(0, 5).accepted && host &&
            host->ingredient == Ingredient::Greens,
        "Occupied board must leave the second ingredient in hand");
  Check(use(0, 15).accepted && !host, "Occupied board has a nearby buffer");
  Advance(session, kCutSeconds);
  Check(use(1, 5).accepted && guest &&
            guest->ingredient == Ingredient::Tenderized,
        "Chopped item retains state");
  Check(!use(1, 1).accepted && guest &&
            guest->ingredient == Ingredient::Tenderized,
        "Do not return cut food to the raw supply");
  Check(use(1, 6).accepted && !guest, "Put pork on the stove");
  Check(use(0, 17).accepted && use(0, 16).accepted && !host,
        "Stage a clean plate near stoves");
  Check(use(0, 16).accepted && host && host->foods.empty(),
        "Retrieve clean plate");
  const Station* stove =
      NearestStation(session.players()[1], session.stations());
  Check(stove && stove->item && stove->elapsed < kBurnSeconds,
        "Prepared food should be reachable");
  Advance(session, std::max(0.f, kCookSeconds - stove->elapsed) + .1f);
  Check(use(0, 6).accepted && host &&
            RecipeBook::Matches(*host, RecipeId::BraisedChop) && !stove->item &&
            stove->elapsed == 0,
        "A held plate collects a cooked item directly");
  Check(!use(0, 17).accepted && host && host->foods.size() == 1,
        "A loaded plate cannot be returned");
  Check(use(0, 16).accepted && use(1, 16).accepted && guest &&
            RecipeBook::Matches(*guest, RecipeId::BraisedChop),
        "Plated dish survives handoff");
  Check(use(1, 9).accepted && !guest && session.revenue() == 12,
        "Teammate can serve exactly once");
}

// 空盘可与暂存的生料交换，不能被交换到加工设备内部。
void TestPlateAtProcessor() {
  for (int id : {5, 6, 24}) {
    GameSession session(LevelId::SunnyKitchen, 1,
                        {RecipeId::BraisedChop, RecipeId::TomatoEgg});
    session.StartGame(0);
    Use(session, id == 24 ? 34 : 1);
    Use(session, 5);
    Advance(session, kCutSeconds + .1f);
    if (id != 5) {
      Use(session, 5);
      Use(session, id);
      if (id == 6) {
        Advance(session, kBurnSeconds + .1f);
      }
    }
    Use(session, 4);
    Check(FollowRoute(session, id), "Reach processor with a clean plate");
    const Json before = SnapshotToJson(session, 1);
    const auto result = session.Interact(0);
    Check(!result.accepted && result.code == RejectCode::WrongRecipe,
          "Reject plating unfinished food, burnt food or a wok missing its "
          "second input");
    const Json after = SnapshotToJson(session, 1);
    Check(before == after, "Rejection must preserve hand, station and timer");
    SnapshotFromJson(after);
  }
}

void TestIslandMenusAndPlatforms() {
  using T = StationType;
  using R = RecipeId;
  using I = Ingredient;
  int combinations = 0;
  for (LevelId campus : {LevelId::SunnyKitchen, LevelId::IslandKitchen}) {
    const auto all = CampusMenu(campus);
    const auto baseline = BuildLevel(campus);
    for (unsigned mask = 1; mask < (1u << all.size()); ++mask) {
      std::vector<R> menu;
      for (std::size_t i = 0; i < all.size(); ++i) {
        if (mask & (1u << i)) {
          menu.push_back(all[i]);
        }
      }
      if (menu.size() > 4) {
        continue;
      }
      ++combinations;
      const auto level = BuildLevel(campus, menu);
      const auto count = [&](T type) {
        return std::count_if(
            level.stations.begin(), level.stations.end(),
            [type](const Station& s) { return s.type == type; });
      };
      const auto required = RequiredStationTypes(menu);
      const bool complete =
          std::all_of(required.begin(), required.end(),
                      [&](T type) { return count(type) > 0; });
      const bool layout = std::equal(
          level.stations.begin(), level.stations.end(),
          baseline.stations.begin(), baseline.stations.end(),
          [](const Station& a, const Station& b) {
            return a.id == b.id && a.center.x == b.center.x &&
                   a.center.y == b.center.y && a.half_size.x == b.half_size.x &&
                   a.half_size.y == b.half_size.y;
          });
      const auto snapshot =
          SnapshotFromJson(SnapshotToJson(GameSession(campus, 1, menu), 1));
      const bool chop = std::find(required.begin(), required.end(),
                                  T::CuttingBoard) != required.end();
      Check(complete && layout && count(T::CuttingBoard) == (chop ? 3 : 0) &&
                snapshot.target_revenue == level.target_revenue &&
                snapshot.menu == menu,
            "Incomplete kitchen or changed island geometry: " + level.name +
                " #" + std::to_string(mask));
      if (mask == 15) {
        const bool spring = campus == LevelId::SunnyKitchen;
        Check(level.target_revenue == (spring ? 40 : 55) &&
                  count(spring ? T::Stove : T::Fryer) == 2,
              "Default revenue and paired cooker");
      }
    }
  }
  Check(combinations == 218, "All 56 Siping and 162 Jiading menus");
  for (T type : {T::Assembly, T::Staging}) {
    Station s;
    s.type = type;
    s.item = Item::Food(I::PorkChop);
    Item plate = Item::Plate();
    Check(PlanPlateAction(plate, s, {R::BraisedChop}) == PlateAction::Exchange,
          "A clean plate and raw ingredient exchange on either platform");
    s.item = Item::Food(I::CookedChop);
    Check(PlanPlateAction(plate, s, {R::BraisedChop}) == PlateAction::Merge,
          "Both surfaces support serving a cooked chop");
    plate.foods.push_back(*s.item);
    Check(PlanPlateAction(plate, s, {R::BraisedChop}) == PlateAction::Reject,
          "No duplicate ingredients on either surface");
  }
}

void TestProcessEdges() {
  using I = Ingredient;
  using R = RecipeId;
  for (const auto& rule : Processes()) {
    Check(FindProcess(rule.station, rule.first, rule.second) == &rule,
          "Unique process");
    if (rule.second != I::None) {
      Check(FindProcess(rule.station, rule.second, rule.first) == &rule,
            "Both ingredient orders");
    }
    Station probe;
    probe.type = rule.station;
    probe.item = Item::Food(rule.first);
    probe.second = rule.second;
    Check(probe.IsProcessing() && ValidBatch(probe),
          "Starting batch must be valid");
    probe.elapsed = rule.seconds;
    Check(!ValidBatch(probe),
          "A completed process cannot retain its raw inputs");
    probe.item = Item::Food(rule.output);
    probe.second = I::None;
    probe.portions = rule.portions;
    Check(!probe.IsProcessing() && ValidBatch(probe), "Ready output is stable");
    probe.elapsed += rule.grace + .01f;
    Check(!ValidBatch(probe), "Reject overdue or unbounded warm batches");
  }
  Item plate = Item::Plate();
  plate.foods = {Item::Food(I::RicePortion), Item::Food(I::Blanched)};
  Check(RecipeBook::Fits(plate, R::AlumniCombo) &&
            !RecipeBook::Matches(plate, R::AlumniCombo),
        "Partial plate is not deliverable");
  plate.foods.push_back(Item::Food(I::RicePortion));
  Check(!RecipeBook::Fits(plate, R::AlumniCombo), "Rice cannot replace pork");
  GameSession s(LevelId::IslandKitchen);
  s.StartGame(0);
  Use(s, 37);
  ProcessAt(s, 26, 1.5f);
  Use(s, 26);
  Use(s, 36);
  ProcessAt(s, 26, 2);
  Check(PlayerState(s).held_item->ingredient == I::MeatMix,
        "Can mix meat after beating the egg");
  Use(s, 12);
  Use(s, 3);
  ProcessAt(s, 5, 2.5f);
  Use(s, 14);
  s.Tick(11);
  Use(s, 14);
  Check(PlayerState(s).held_item->IsBurnt(),
        "Uncollected noodles spoil after grace");
  Use(s, 7);
  Use(s, 34);
  ProcessAt(s, 11, 2.5f);
  Use(s, 39);
  s.Tick(9);
  Use(s, 39);
  Check(PlayerState(s).held_item->IsBurnt(), "Fryer burns on time");
}

void TestOrderSequenceCycles() {
  GameSession session(LevelId::SunnyKitchen);
  session.StartGame(0);
  Advance(session, 5);
  Check(session.orders().empty() && session.next_customer() == 1,
        "Manually accept the first customer");
  Use(session, 1);
  Check(!Visit(session, 19).accepted && session.next_customer() == 1,
        "Hands must be free");
  Use(session, 1);
  for (int i = 0; i < 3; ++i) {
    Use(session, 19);
  }
  Advance(session, 96);
  Check(session.orders().empty() && !session.revenue(),
        "Expired tickets leave without paying");
  for (int i = 0; i < 3; ++i) {
    Use(session, 19);
  }
  Advance(session, 61);
  Check(session.orders().size() == 1, "Orders expire at recipe-specific times");
  Use(session, 19);
  Check(session.orders().back().id == 7 &&
            session.orders().back().recipe == RecipeId::BraisedChop,
        "Customer sequence repeats with a unique ID");
}

void TestBakery() {
  GameSession s(LevelId::SunnyKitchen);
  s.StartGame(0);
  Use(s, 19);
  Use(s, 19);
  Use(s, 19);
  Advance(s, 96);
  Use(s, 19);
  Use(s, 19);
  Use(s, 20);
  Check(
      !Visit(s, 5).accepted && !Visit(s, 22).accepted && !Visit(s, 6).accepted,
      "Tea cannot be cut, baked or fried");
  Use(s, 21);
  Check(!Visit(s, 21).accepted, "Wait until brewed");
  Advance(s, 10.1f);
  Use(s, 21);
  Check(RecipeBook::Matches(*PlayerState(s).held_item, RecipeId::MilkTea),
        "The drink machine stops automatically");
  Use(s, 9);
  Check(s.revenue() == 6, "Tea needs no plate");
  Use(s, 19);
  Use(s, 3);
  Check(!Visit(s, 21).accepted, "Dough cannot be brewed");
  Use(s, 22);
  Advance(s, 2);
  s.SetPaused(0, true);
  Advance(s, 6);
  s.SetPaused(0, false);
  Check(!Visit(s, 22).accepted, "Pause freezes the oven");
  Advance(s, 3.1f);
  Use(s, 22);
  Check(PlayerState(s).held_item->ingredient == Ingredient::Bread &&
            !Visit(s, 9).accepted,
        "Unplated bread cannot be sold as noodles");
  Use(s, 8);
  Use(s, 4);
  Use(s, 8);
  Check(!RecipeBook::Matches(*PlayerState(s).held_item, RecipeId::OilNoodles),
        "Bread differs from noodles");
  Use(s, 9);
  Check(s.revenue() == 13, "Bread and tea revenue");
  Use(s, 3);
  Use(s, 5);
  Advance(s, 2.6f);
  Use(s, 5);
  Check(!Visit(s, 22).accepted, "Cut dough cannot be baked");
  Use(s, 7);
  Use(s, 3);
  Use(s, 22);
  Advance(s, 10.1f);
  Use(s, 22);
  Check(PlayerState(s).held_item->IsBurnt() && !Visit(s, 9).accepted,
        "Overbaked food burns");

  GameSession j(LevelId::IslandKitchen, 2);
  j.SetConnected(1, true);
  j.SetReady(0, true);
  j.SetReady(1, true);
  j.StartGame(0);
  for (int i = 0; i < 4; ++i) {
    Use(j, 19, i % 2);
  }
  Advance(j, 96);
  for (int i = 0; i < 4; ++i) {
    Use(j, 19, i % 2);
  }
  Check(j.orders()[2].recipe == RecipeId::TeaSet &&
            j.orders().back().recipe == RecipeId::ChopBun,
        "Jiading adds two bakery recipes");
  Use(j, 20, 1);
  Use(j, 32, 1);
  Use(j, 3);
  Use(j, 29);
  Advance(j, 5.1f);
  Use(j, 29);
  Use(j, 30);
  Use(j, 17);
  Use(j, 30);
  Use(j, 30);
  Use(j, 32, 1);
  Use(j, 30, 1);
  auto snap = SnapshotFromJson(SnapshotToJson(j, 321));
  Check(snap.next_customer == 9 &&
            RecipeBook::Matches(*snap.players[1].held_item, RecipeId::TeaSet),
        "Shared ticket and tea set survive network serialization");
  Use(j, 9, 1);
  Check(j.revenue() == 12, "Guest can serve afternoon tea");
  Cook(j, 1);
  Use(j, 8);
  Use(j, 4);
  Use(j, 8);
  Use(j, 8);
  Use(j, 3);
  Use(j, 22);
  Advance(j, kBakeSeconds + .1f);
  Use(j, 22);
  Use(j, 8);
  Use(j, 9);
  Check(j.revenue() == 28 && j.orders()[1].recipe == RecipeId::Toast,
        "Chop bun is distinct from a pork chop");
}

// 每日菜单既是选关配置也是联机快照的一部分；工位布局必须由同一份菜单推导。
void TestDailyMenuAndDynamicKitchen() {
  const auto sunny = CampusMenu(LevelId::SunnyKitchen);
  const auto island = CampusMenu(LevelId::IslandKitchen);
  Check(sunny.size() == 6 && island.size() == 8,
        "Each campus must expose its own full candidate menu");
  Check(std::find(sunny.begin(), sunny.end(), RecipeId::TomatoEgg) !=
                sunny.end() &&
            std::find(island.begin(), island.end(), RecipeId::SweetRibs) !=
                island.end() &&
            std::find(sunny.begin(), sunny.end(), RecipeId::SweetRibs) ==
                sunny.end(),
        "Campus candidate menus must contain their own specialty dishes only");
  Check(ValidDailyMenu(LevelId::SunnyKitchen, {RecipeId::BraisedChop}) &&
            ValidDailyMenu(LevelId::SunnyKitchen,
                           {RecipeId::OilNoodles, RecipeId::MilkTea,
                            RecipeId::TomatoEgg, RecipeId::Toast}),
        "One to four distinct campus dishes form a valid daily menu");
  Check(ValidDailyMenu(LevelId::SunnyKitchen, sunny) &&
            ValidDailyMenu(LevelId::IslandKitchen, island),
        "The full legacy sequence stays valid for snapshots and regression "
        "tests");
  Check(!ValidDailyMenu(LevelId::SunnyKitchen, {}) &&
            !ValidDailyMenu(LevelId::SunnyKitchen, {RecipeId::SweetRibs}) &&
            !ValidDailyMenu(LevelId::SunnyKitchen,
                            {RecipeId::BraisedChop, RecipeId::BraisedChop}) &&
            !ValidDailyMenu(
                LevelId::SunnyKitchen,
                {RecipeId::BraisedChop, RecipeId::OilNoodles,
                 RecipeId::AlumniCombo, RecipeId::MilkTea, RecipeId::Toast}),
        "Empty, cross-campus, duplicated and five-dish menus must be rejected");
  CheckInvalid(
      [] { GameSession bad(LevelId::SunnyKitchen, 1, {RecipeId::SweetRibs}); },
      "A game session must not start with a dish from another campus");
  CheckInvalid(
      [] {
        RoomController bad(LevelId::SunnyKitchen, true, {RecipeId::SweetRibs});
      },
      "A room must not be created with a menu outside its campus");

  const auto count_type = [](const KitchenLevel& level, StationType type) {
    return static_cast<int>(
        std::count_if(level.stations.begin(), level.stations.end(),
                      [type](const Station& s) { return s.type == type; }));
  };
  const auto full = BuildLevel(LevelId::SunnyKitchen);
  const auto only_chop =
      BuildLevel(LevelId::SunnyKitchen, {RecipeId::BraisedChop});
  const auto needed = RequiredStationTypes({RecipeId::BraisedChop});
  bool layout_preserved = only_chop.stations.size() == full.stations.size();
  for (std::size_t i = 0; i < full.stations.size() && layout_preserved; ++i) {
    const auto& source = full.stations[i];
    const auto& actual = only_chop.stations[i];
    const bool structural = source.type == StationType::Customer ||
                            source.type == StationType::Serving ||
                            source.type == StationType::Trash ||
                            source.type == StationType::Staging;
    const bool used =
        std::find(needed.begin(), needed.end(), source.type) != needed.end();
    const StationType expected =
        !structural && !used ? StationType::Staging : source.type;
    layout_preserved =
        actual.id == source.id && actual.center.x == source.center.x &&
        actual.center.y == source.center.y &&
        actual.half_size.x == source.half_size.x &&
        actual.half_size.y == source.half_size.y && actual.type == expected;
  }
  Check(layout_preserved,
        "Every unused slot must become an ordinary staging counter at the "
        "same place");
  Check(count_type(only_chop, StationType::PorkChopSource) == 1 &&
            count_type(only_chop, StationType::GreensSource) == 0 &&
            count_type(only_chop, StationType::DoughSource) == 0 &&
            count_type(only_chop, StationType::TomatoSource) == 0 &&
            count_type(only_chop, StationType::EggSource) == 0 &&
            count_type(only_chop, StationType::RiceSource) == 0 &&
            count_type(only_chop, StationType::Wok) == 0 &&
            count_type(only_chop, StationType::Mixer) == 0 &&
            count_type(only_chop, StationType::Soup) == 0 &&
            count_type(only_chop, StationType::Oven) == 0 &&
            count_type(only_chop, StationType::TeaSource) == 0 &&
            count_type(only_chop, StationType::Brewer) == 0,
        "A pork-chop-only menu must remove every unused crate and appliance");
  Check(count_type(only_chop, StationType::CuttingBoard) ==
                count_type(full, StationType::CuttingBoard) &&
            count_type(only_chop, StationType::Stove) ==
                count_type(full, StationType::Stove) &&
            count_type(only_chop, StationType::PlateSource) > 0 &&
            count_type(only_chop, StationType::Assembly) > 0 &&
            count_type(only_chop, StationType::Customer) == 1 &&
            count_type(only_chop, StationType::Serving) == 1 &&
            count_type(only_chop, StationType::Trash) == 1,
        "A plated dish keeps cutting, stove, plates and assembly but not "
        "unrelated tools");
  Check(count_type(only_chop, StationType::Staging) >
            count_type(full, StationType::Staging),
        "Removed appliances must add to the visible staging counters");

  const auto milk_only = BuildLevel(LevelId::SunnyKitchen, {RecipeId::MilkTea});
  Check(milk_only.target_revenue == 30 && only_chop.target_revenue == 40,
        "Single dish target is capped by the campus goal");
  Check(count_type(milk_only, StationType::TeaSource) == 1 &&
            count_type(milk_only, StationType::Brewer) == 2 &&
            count_type(milk_only, StationType::PlateSource) == 0 &&
            count_type(milk_only, StationType::Assembly) == 0 &&
            count_type(milk_only, StationType::CuttingBoard) == 0 &&
            count_type(milk_only, StationType::Stove) == 0 &&
            count_type(milk_only, StationType::Trash) == 1 &&
            count_type(milk_only, StationType::Staging) >
                count_type(full, StationType::Staging),
        "Direct-delivery milk tea needs only tea, brewer and structural "
        "counters");
  const auto full_island = BuildLevel(LevelId::IslandKitchen);
  const auto island_four = BuildLevel(
      LevelId::IslandKitchen, {RecipeId::SeaweedWing, RecipeId::SweetRibs,
                               RecipeId::NanchangNoodles, RecipeId::TeaSet});
  Check(count_type(island_four, StationType::WingSource) == 1 &&
            count_type(island_four, StationType::RibSource) == 1 &&
            count_type(island_four, StationType::DoughSource) == 1 &&
            count_type(island_four, StationType::GreensSource) == 1 &&
            count_type(island_four, StationType::Fryer) == 2 &&
            count_type(island_four, StationType::Glaze) == 1 &&
            count_type(island_four, StationType::Seasoning) == 1 &&
            count_type(island_four, StationType::Soup) == 1 &&
            count_type(island_four, StationType::Wok) == 1 &&
            count_type(island_four, StationType::Oven) ==
                count_type(full_island, StationType::Oven) &&
            count_type(island_four, StationType::CuttingBoard) ==
                count_type(full_island, StationType::CuttingBoard) &&
            count_type(island_four, StationType::TeaSource) == 1 &&
            count_type(island_four, StationType::Brewer) ==
                count_type(full_island, StationType::Brewer) &&
            count_type(island_four, StationType::TomatoSource) == 0 &&
            count_type(island_four, StationType::EggSource) == 0 &&
            count_type(island_four, StationType::RiceCooker) == 0,
        "Four island dishes must keep exactly the equipment their process "
        "chains reach");

  const std::vector<RecipeId> today{RecipeId::MilkTea, RecipeId::BraisedChop,
                                    RecipeId::Toast};
  GameSession session(LevelId::SunnyKitchen, 1, today);
  session.StartGame(0);
  Check(session.level().order_sequence == today,
        "The session level must use the selected daily menu");
  const auto snap = SnapshotFromJson(SnapshotToJson(session, 1));
  Check(snap.menu == today,
        "The authoritative snapshot must carry the selected menu");
  const auto expected_level = BuildLevel(LevelId::SunnyKitchen, today);
  bool stations_match = snap.stations.size() == expected_level.stations.size();
  for (std::size_t i = 0; i < snap.stations.size() && stations_match; ++i) {
    stations_match = snap.stations[i].type == expected_level.stations[i].type;
  }
  Check(stations_match,
        "Session stations must follow the layout derived from the menu");
  Use(session, 19);
  Use(session, 19);
  Use(session, 19);
  Check(session.orders().size() == 3 &&
            session.orders()[0].recipe == RecipeId::MilkTea &&
            session.orders()[1].recipe == RecipeId::BraisedChop &&
            session.orders()[2].recipe == RecipeId::Toast,
        "Customers must order only the chosen dishes in the chosen order");
  Use(session, 20);
  Use(session, 21);
  Advance(session, 10.1f);
  Use(session, 21);
  Use(session, 9);
  Check(session.revenue() == RecipeBook::Get(RecipeId::MilkTea).price &&
            session.orders().size() == 2,
        "Milk tea ordered from a reduced menu must remain deliverable for its "
        "price");

  GameSession mission_session(LevelId::SunnyKitchen, 1,
                              {RecipeId::BraisedChop});
  mission_session.StartGame(0);
  Use(mission_session, 19);
  Json baseline = SnapshotToJson(mission_session, 4);
  Check(baseline["menu"].size() == 1 &&
            baseline["menu"][0] == static_cast<int>(RecipeId::BraisedChop),
        "Protocol seven writes the daily menu into snapshots");
  Check(SnapshotFromJson(baseline).menu ==
            std::vector<RecipeId>{RecipeId::BraisedChop},
        "A reduced daily menu survives a protocol round trip");
  Json forged_mission = baseline;
  forged_mission["revenue"] = 15;
  forged_mission["mission_completed"] = true;
  CheckInvalid(
      [&] { SnapshotFromJson(forged_mission); },
      "A mission cannot be completed when its dish is not on today's menu");
  Json off_menu_order = baseline;
  off_menu_order["orders"][0]["recipe"] =
      static_cast<int>(RecipeId::OilNoodles);
  CheckInvalid([&] { SnapshotFromJson(off_menu_order); },
               "An order outside the selected daily menu must be rejected");
  Json missing_menu = baseline;
  missing_menu.erase("menu");
  CheckInvalid([&] { SnapshotFromJson(missing_menu); },
               "Protocol seven requires the daily menu field");
  Json bad_menu = baseline;
  bad_menu["menu"] = std::vector<int>{};
  CheckInvalid([&] { SnapshotFromJson(bad_menu); },
               "A snapshot cannot carry an empty menu");
  bad_menu["menu"] = std::vector<int>{static_cast<int>(RecipeId::SweetRibs)};
  CheckInvalid([&] { SnapshotFromJson(bad_menu); },
               "A snapshot cannot carry another campus's dish");
  bad_menu["menu"] = std::vector<int>{static_cast<int>(RecipeId::BraisedChop),
                                      static_cast<int>(RecipeId::BraisedChop)};
  CheckInvalid([&] { SnapshotFromJson(bad_menu); },
               "A snapshot menu cannot repeat a dish");
  bad_menu["menu"] = std::vector<int>{static_cast<int>(RecipeId::BraisedChop),
                                      static_cast<int>(RecipeId::OilNoodles),
                                      static_cast<int>(RecipeId::AlumniCombo),
                                      static_cast<int>(RecipeId::MilkTea),
                                      static_cast<int>(RecipeId::Toast)};
  CheckInvalid([&] { SnapshotFromJson(bad_menu); },
               "A snapshot menu cannot contain more than four dishes");
  bad_menu["menu"] = std::vector<int>{99};
  CheckInvalid([&] { SnapshotFromJson(bad_menu); },
               "A snapshot menu cannot contain unknown recipe ids");
  Json forgotten_slot = baseline;
  int forgotten_index = -1;
  const auto chop_layout =
      BuildLevel(LevelId::SunnyKitchen, {RecipeId::BraisedChop});
  for (std::size_t i = 0; i < full.stations.size(); ++i) {
    if (chop_layout.stations[i].type == StationType::Staging &&
        full.stations[i].type != StationType::Staging) {
      forgotten_index = static_cast<int>(i);
      break;
    }
  }
  Check(forgotten_index >= 0,
        "A reduced menu must replace at least one appliance with staging");
  if (forgotten_index >= 0) {
    forgotten_slot["stations"][forgotten_index]["type"] =
        static_cast<int>(full.stations[forgotten_index].type);
    CheckInvalid(
        [&] { SnapshotFromJson(forgotten_slot); },
        "A snapshot cannot restore equipment the daily menu does not use");
  }

  const std::vector<RecipeId> room_menu{RecipeId::MilkTea, RecipeId::Toast};
  RoomController room(LevelId::SunnyKitchen, true, room_menu);
  const auto joiner = room.Join("伙伴", "");
  Check(joiner.accepted && room.Snapshot().menu == room_menu,
        "A LAN room must keep its host-selected menu in authoritative state");
  Check(room.SnapshotMessage().at("snapshot").at("menu").size() == 2,
        "The host snapshot sent to joiners must include the selected menu");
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
      [&](const std::string& name, const std::string& token) {
        return room.Join(name, token);
      },
      [&](int id, const Command& command) {
        const ActionResult result = room.Apply(id, command);
        return Json{{"protocol", kProtocolVersion},
                    {"type", "ack"},
                    {"accepted", result.accepted},
                    {"message", result.message},
                    {"sequence", command.sequence}};
      },
      [&](int id) { room.MarkConnected(id, false); },
      [&] { return room.SnapshotMessage(); }, report);
  const uint16_t port = host.BoundPort();
  Check(started && port != 0,
        "Loopback host should bind an ephemeral LAN test port");
  LanTransport competing;
  Check(!competing.StartHost(port, {}, {}, {}, {}, report),
        "A second host must not steal the listening port");
  LanTransport client;
  std::mutex messages_mutex;
  std::vector<Json> messages;
  client.StartClient(
      "127.0.0.1", port, "", "测试伙伴",
      [&](const Json& value) {
        std::lock_guard<std::mutex> lock(messages_mutex);
        messages.push_back(value);
      },
      report);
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
  Check(joined && !token.empty(),
        "TCP client must join and receive reconnect token");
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
  Check(acknowledged,
        "LAN command must receive an authoritative acknowledgement");
  Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted &&
            room.Apply(0, {"start", 2, 0, 0, false}).accepted,
        "Start real loopback match");
  client.SendCommand({"move", 2, 1, 0, true});
  bool saw_sprint = false;
  for (int i = 0; i < 100 && !saw_sprint; ++i) {
    room.Tick(kFixedStep);
    host.BroadcastSnapshots();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::lock_guard<std::mutex> lock(messages_mutex);
    for (const auto& value : messages) {
      if (value.value("type", "") != "snapshot") {
        continue;
      }
      const auto state = SnapshotFromJson(value.at("snapshot"));
      const auto& partner = state.players[1];
      if (partner.facing == Facing::Right &&
          partner.stamina < kStaminaSeconds) {
        saw_sprint = true;
      }
    }
  }
  Check(saw_sprint,
        "TCP snapshot must report actual guest facing and sprint cost");
  // 房主从四平路出生点向左走到柜台，重复发送同一条命令不会移动两位顾客。
  Check(room.Apply(0, {"move", 3, -1, -.26f}).accepted,
        "Host approaches the queue");
  for (int i = 0; i < 38; ++i) {
    room.Tick(kFixedStep);
  }
  room.Apply(0, {"move", 4, 0, 0});
  Check(room.Apply(0, {"interact", 5}).accepted &&
            room.Apply(0, {"interact", 5}).accepted &&
            room.Snapshot().next_customer == 2,
        "Retransmit cannot accept two tickets");
  bool saw_ticket = false;
  for (int i = 0; i < 100 && !saw_ticket; ++i) {
    host.BroadcastSnapshots();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::lock_guard<std::mutex> lock(messages_mutex);
    for (const auto& value : messages) {
      if (value.value("type", "") != "snapshot") {
        continue;
      }
      auto state = SnapshotFromJson(value.at("snapshot"));
      if (state.next_customer == 2 && state.orders.size() == 1 &&
          state.orders.front().recipe == RecipeId::BraisedChop) {
        saw_ticket = true;
      }
    }
  }
  Check(saw_ticket, "The other chef receives the accepted ticket via TCP");
  client.Stop();
  // 等待房主实际观察到离线再发起重连，避免被误判为同时登录两个客户端。
  bool host_saw_disconnect = false;
  for (int wait = 0; wait < 200 && !host_saw_disconnect; ++wait) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const GameSnapshot state = room.Snapshot();
    host_saw_disconnect =
        state.players.size() > 1 && !state.players[1].connected;
  }
  Check(host_saw_disconnect,
        "Host must observe the dropped client before a token reconnect");
  LanTransport reconnected;
  std::atomic<bool> restored{false};
  reconnected.StartClient(
      "127.0.0.1", port, token, "测试伙伴",
      [&](const Json& value) {
        if (value.value("type", "") == "join_ok") {
          restored = true;
        }
      },
      report);
  for (int wait = 0; wait < 200 && !restored.load(); ++wait) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  Check(restored.load(), "A disconnected client must rejoin using saved token");
  reconnected.Stop();
  host.Stop();
}

}  // namespace

int RunGameTests() {
  // 统一登记无参测试函数，第一项失败时保留失败点之前的所有成功输出。
  const std::vector<std::pair<std::string, std::function<void()>>> tests{
      {"Station targeting and snapshot agreement", TestStationTargeting},
      {"Routes to every station on both maps", TestRoutesToStations},
      {"Island combination and incorrect delivery", TestIslandCombination},
      {"Recipes and complete delivery", TestRecipesAndDelivery},
      {"Campus missions, one-time bonuses and reset", TestCampusMissions},
      {"Hands, processing, pause, burn and finish",
       TestHandsProcessingBurnAndRestart},
      {"Collisions and invalid input", TestCollisionsAndInvalidInput},
      {"Four facings, sprint, recovery and collision", TestChefMovement},
      {"Two-chef handoff, exchange, returns and direct plating",
       TestHandoffAndPlating},
      {"Bakery, drinks and two-chef Jiading meals", TestBakery},
      {"Clean plate cannot enter a processor", TestPlateAtProcessor},
      {"All 218 menus, island geometry and platform actions",
       TestIslandMenusAndPlatforms},
      {"Process rules, partial plates and overcooking", TestProcessEdges},
      {"Order sequence cycling", TestOrderSequenceCycles},
      {"Protocol and concurrency", TestProtocolAndRoomConcurrency},
      {"Daily menu and dynamic kitchen", TestDailyMenuAndDynamicKitchen},
      {"Loopback LAN and reconnect", TestLanTransport},
  };
  try {
    for (const auto& [name, test] : tests) {
      test();
      std::cout << "[PASS] " << name << std::endl;
    }
    std::cout << assertions << " assertions passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}

}  // namespace kitchen

int main() { return kitchen::RunGameTests(); }
