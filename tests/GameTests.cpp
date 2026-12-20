#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <queue>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/GameSession.h"
#include "net/LanTransport.h"

using namespace kitchen;

namespace {

int assertions = 0;

void Check(bool condition, const std::string& message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}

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

void Advance(GameSession& session, float seconds) {
    const int steps = std::max(1, static_cast<int>(std::ceil(seconds / 0.025F)));
    for (int i = 0; i < steps; ++i) session.Tick(seconds / static_cast<float>(steps));
}

const Player& P(const GameSession& session, int player_id) {
    return session.players().at(static_cast<size_t>(player_id));
}

// ---------------------------------------------------------------------------
// Grid navigation: the tests drive the same walking rules as the game, so a
// BFS over the level's own walls/stations finds valid interaction spots for
// every canteen layout instead of hard-coded per-map waypoint lists.
// ---------------------------------------------------------------------------
constexpr float kCell = 5.0F;

bool Walkable(const GameSession& session, float x, float y, float margin) {
    const KitchenLevel& level = session.level();
    const float r = kPlayerRadius + margin;
    if (x < r || y < r || x > level.world_size.x - r || y > level.world_size.y - r) return false;
    for (const Rect& wall : level.walls) {
        if (std::abs(x - wall.center.x) < wall.half_size.x + r &&
            std::abs(y - wall.center.y) < wall.half_size.y + r) return false;
    }
    for (const Station& station : session.stations()) {
        if (std::abs(x - station.center.x) < station.half_size.x + r &&
            std::abs(y - station.center.y) < station.half_size.y + r) return false;
    }
    return true;
}

bool CanInteractAt(const Station& station, float x, float y) {
    const float dx = std::max(std::abs(x - station.center.x) - station.half_size.x, 0.0F);
    const float dy = std::max(std::abs(y - station.center.y) - station.half_size.y, 0.0F);
    // Keep a 6 px safety margin inside the game's 42 px interaction radius so
    // waypoint rounding never pushes the player out of reach.
    return dx * dx + dy * dy <= 36.0F * 36.0F;
}

int NearestInteractable(const GameSession& session, float x, float y) {
    int best = -1;
    float best_distance = std::numeric_limits<float>::max();
    for (size_t i = 0; i < session.stations().size(); ++i) {
        const Station& station = session.stations()[i];
        if (!CanInteractAt(station, x, y)) continue;
        const float dx = x - station.center.x;
        const float dy = y - station.center.y;
        const float distance = dx * dx + dy * dy;
        // Mirror GameSession::Interact: later stations win exact distance ties.
        if (distance <= best_distance) {
            best_distance = distance;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// A waypoint is only accepted when the target station is unambiguously the
// nearest interactable one: rounding during the final approach must never flip
// the choice to a neighbouring counter (e.g. a crate next to the plate rack).
bool TargetClearlyNearest(const GameSession& session, float x, float y, int target_index,
                          float margin) {
    if (NearestInteractable(session, x, y) != target_index) return false;
    const auto& stations = session.stations();
    const Vec2 point{x, y};
    const float mine = std::sqrt(DistanceSquared(point, stations[static_cast<size_t>(target_index)].center));
    for (size_t i = 0; i < stations.size(); ++i) {
        if (static_cast<int>(i) == target_index) continue;
        const Station& other = stations[i];
        const float dx = std::max(std::abs(x - other.center.x) - other.half_size.x, 0.0F);
        const float dy = std::max(std::abs(y - other.center.y) - other.half_size.y, 0.0F);
        if (dx * dx + dy * dy > 42.0F * 42.0F) continue;
        if (std::sqrt(DistanceSquared(point, other.center)) <= mine + margin) return false;
    }
    return true;
}

bool SegmentClear(const GameSession& session, const Vec2& a, const Vec2& b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    const int steps = std::max(1, static_cast<int>(std::ceil(length / 3.0F)));
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        if (!Walkable(session, a.x + dx * t, a.y + dy * t, 2.0F)) return false;
    }
    return true;
}

std::vector<Vec2> FindRoute(const GameSession& session, int player_id, int target_index) {
    const KitchenLevel& level = session.level();
    const int cols = static_cast<int>(level.world_size.x / kCell);
    const int rows = static_cast<int>(level.world_size.y / kCell);
    auto center = [](int ix, int iy) { return Vec2{ix * kCell + kCell * .5F, iy * kCell + kCell * .5F}; };
    auto cell_of = [&](const Vec2& p) {
        return std::pair<int, int>{
            std::clamp(static_cast<int>(p.x / kCell), 0, cols - 1),
            std::clamp(static_cast<int>(p.y / kCell), 0, rows - 1)};
    };
    const Vec2 start_pos = P(session, player_id).position;
    const auto [sx, sy] = cell_of(start_pos);
    std::vector<int> parent(static_cast<size_t>(cols * rows), -2);
    std::queue<int> open;
    int start = sy * cols + sx;
    if (!Walkable(session, start_pos.x, start_pos.y, 2.0F)) {
        // Find the closest walkable cell when the player starts near a counter.
        int best = -1;
        float best_distance = std::numeric_limits<float>::max();
        for (int iy = 0; iy < rows; ++iy) {
            for (int ix = 0; ix < cols; ++ix) {
                const Vec2 c = center(ix, iy);
                if (!Walkable(session, c.x, c.y, 2.0F)) continue;
                const float d = (c.x - start_pos.x) * (c.x - start_pos.x) +
                                (c.y - start_pos.y) * (c.y - start_pos.y);
                if (d < best_distance) {
                    best_distance = d;
                    best = iy * cols + ix;
                }
            }
        }
        if (best < 0) throw std::runtime_error("No walkable cell on the map");
        start = best;
    }
    parent[static_cast<size_t>(start)] = -1;
    open.push(start);
    int goal = -1;
    const auto& stations = session.stations();
    while (!open.empty()) {
        const int current = open.front();
        open.pop();
        const int ix = current % cols, iy = current / cols;
        const Vec2 c = center(ix, iy);
        if (Walkable(session, c.x, c.y, 2.0F) &&
            TargetClearlyNearest(session, c.x, c.y, target_index, 1.5F)) {
            goal = current;
            break;
        }
        const int dx[4] = {1, -1, 0, 0};
        const int dy[4] = {0, 0, 1, -1};
        for (int dir = 0; dir < 4; ++dir) {
            const int nx = ix + dx[dir], ny = iy + dy[dir];
            if (nx < 0 || ny < 0 || nx >= cols || ny >= rows) continue;
            const int next = ny * cols + nx;
            if (parent[static_cast<size_t>(next)] != -2) continue;
            const Vec2 nc = center(nx, ny);
            if (!Walkable(session, nc.x, nc.y, 3.0F)) continue;
            parent[static_cast<size_t>(next)] = current;
            open.push(next);
        }
    }
    if (goal < 0) {
        throw std::runtime_error("No reachable interaction cell for " +
                                 StationName(stations[static_cast<size_t>(target_index)].type));
    }
    std::vector<Vec2> cells;
    for (int cell = goal; cell >= 0; cell = parent[static_cast<size_t>(cell)]) {
        cells.push_back(center(cell % cols, cell / cols));
    }
    std::reverse(cells.begin(), cells.end());
    // String-pull: jump to the farthest cell reachable in a straight walkable line.
    std::vector<Vec2> route;
    Vec2 anchor = start_pos;
    size_t index = 0;
    while (index < cells.size()) {
        size_t far = index;
        for (size_t j = index + 1; j < cells.size(); ++j) {
            if (SegmentClear(session, anchor, cells[j])) far = j;
        }
        route.push_back(cells[far]);
        anchor = cells[far];
        index = far + 1;
    }
    return route;
}

void MovePlayerTo(GameSession& session, int player_id, float target_x, float target_y) {
    for (int step = 0; step < 4000; ++step) {
        const Vec2 start = P(session, player_id).position;
        const float dx = target_x - start.x;
        const float dy = target_y - start.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (distance < 0.1F) {
            session.SetDirection(player_id, 0.0F, 0.0F);
            return;
        }
        session.SetDirection(player_id, dx / distance, dy / distance);
        session.Tick(std::min(0.025F, distance / kPlayerSpeed));
    }
    throw std::runtime_error("Navigation could not reach requested test waypoint");
}

int StationIndex(const GameSession& session, StationType type, int nth = 0) {
    int seen = 0;
    for (size_t i = 0; i < session.stations().size(); ++i) {
        if (session.stations()[i].type != type) continue;
        if (seen == nth) return static_cast<int>(i);
        ++seen;
    }
    throw std::runtime_error("Station not found: " + StationName(type));
}

void GoTo(GameSession& session, int player_id, StationType type, int nth = 0) {
    const int target = StationIndex(session, type, nth);
    const std::vector<Vec2> route = FindRoute(session, player_id, target);
    for (const Vec2& waypoint : route) MovePlayerTo(session, player_id, waypoint.x, waypoint.y);
    session.SetDirection(player_id, 0.0F, 0.0F);
    const Vec2 pos = P(session, player_id).position;
    if (NearestInteractable(session, pos.x, pos.y) != target) {
        throw std::runtime_error(std::string("Navigation stopped out of range of ") + StationName(type));
    }
}

ActionResult InteractWith(GameSession& session, int player_id, StationType type, int nth = 0) {
    GoTo(session, player_id, type, nth);
    return session.Interact(player_id);
}

void CheckOk(const ActionResult& result, const std::string& what) {
    Check(result.accepted, what + ": " + result.message);
}

void TakeIngredient(GameSession& session, int player_id, StationType source) {
    const ActionResult result = InteractWith(session, player_id, source);
    CheckOk(result, std::string("Take from ") + StationName(source));
    Check(P(session, player_id).held_item.has_value() &&
              P(session, player_id).held_item->kind == ItemKind::Food,
          "Source station must put food in hand");
}

void PlaceOn(GameSession& session, int player_id, StationType type, int nth = 0) {
    const ActionResult result = InteractWith(session, player_id, type, nth);
    CheckOk(result, std::string("Place on ") + StationName(type));
    Check(!P(session, player_id).held_item.has_value(), "Hands must be empty after placing");
}

void TakeFrom(GameSession& session, int player_id, StationType type, int nth = 0) {
    const ActionResult result = InteractWith(session, player_id, type, nth);
    CheckOk(result, std::string("Take from ") + StationName(type));
    Check(P(session, player_id).held_item.has_value(), "Taking must fill the hand");
}

void ProcessPrep(GameSession& session, int player_id, StationType prep, int nth = 0) {
    PlaceOn(session, player_id, prep, nth);
    Advance(session, ProcessorSeconds(prep) + 0.15F);
    TakeFrom(session, player_id, prep, nth);
    const Item& held = *P(session, player_id).held_item;
    Check(held.chopped && held.heat == HeatState::Raw,
          "Prep station must finish chopping/marinating without cooking");
}

void ProcessHeat(GameSession& session, int player_id, StationType heat, int nth = 0) {
    PlaceOn(session, player_id, heat, nth);
    Advance(session, ProcessorSeconds(heat) + 0.15F);
    TakeFrom(session, player_id, heat, nth);
    Check(P(session, player_id).held_item->heat == HeatState::Cooked,
          "Heated station must cook the food");
}

void PlacePlate(GameSession& session, int player_id, StationType assembly, int nth = 0) {
    Check(!P(session, player_id).held_item.has_value(), "Hands must be empty before taking a plate");
    TakeFrom(session, player_id, StationType::PlateSource);
    Check(P(session, player_id).held_item->kind == ItemKind::Plate, "Plate source must give a plate");
    PlaceOn(session, player_id, assembly, nth);
}

void MergeIntoPlate(GameSession& session, int player_id, StationType assembly, int nth = 0) {
    const ActionResult result = InteractWith(session, player_id, assembly, nth);
    CheckOk(result, "Merge into plate");
    Check(P(session, player_id).held_item.has_value() &&
              P(session, player_id).held_item->kind == ItemKind::Plate,
          "Merging must return the plate to hand");
}

ActionResult Serve(GameSession& session, int player_id) {
    return InteractWith(session, player_id, StationType::Serving);
}

bool HasStation(const KitchenLevel& level, StationType type) {
    return std::any_of(level.stations.begin(), level.stations.end(),
                       [type](const Station& station) { return station.type == type; });
}

bool CanMakeRecipe(const KitchenLevel& level, RecipeId recipe_id) {
    const Recipe& recipe = RecipeBook::Get(recipe_id);
    if (recipe.required_foods.empty()) return false;
    for (const Item& food : recipe.required_foods) {
        bool source = false;
        for (const Station& station : level.stations) {
            if (IsSourceStation(station.type) && SourceIngredient(station.type) == food.ingredient) {
                source = true;
            }
        }
        if (!source) return false;
        if (food.ingredient == Ingredient::PorkChop && !HasStation(level, StationType::Marinate)) {
            return false;
        }
        if (IngredientNeedsPrep(food.ingredient) && !HasStation(level, StationType::CuttingBoard)) {
            return false;
        }
        if (food.heat == HeatState::Cooked) {
            bool heater = false;
            if (food.ingredient == Ingredient::Soybean) {
                heater = HasStation(level, StationType::SoyMilkMachine);
            } else if (food.ingredient == Ingredient::Noodles) {
                heater = HasStation(level, StationType::NoodlePot);
            } else if (!food.chopped) {
                heater = HasStation(level, StationType::Steamer);
            } else {
                heater = HasStation(level, StationType::Stove) || HasStation(level, StationType::Fryer) ||
                         HasStation(level, StationType::Braiser) || HasStation(level, StationType::Steamer);
            }
            if (!heater) return false;
        }
    }
    return HasStation(level, StationType::PlateSource) && HasStation(level, StationType::Assembly) &&
           HasStation(level, StationType::Serving) && HasStation(level, StationType::Trash);
}

Item ExactPlate(RecipeId id) {
    Item plate = Item::Plate();
    for (const Item& food : RecipeBook::Get(id).required_foods) {
        plate.foods.push_back(food);
    }
    return plate;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------
void TestMenuAndRecipeBook() {
    const std::vector<Recipe> recipes = RecipeBook::All();
    Check(recipes.size() == 14, "Tongji menu must define 14 recipes");
    int v1 = 0, v2 = 0, v3 = 0;
    for (const Recipe& recipe : recipes) {
        Check(recipe.points > 0 && !recipe.name.empty() && !recipe.brief.empty(),
              "Every recipe needs name, brief and points");
        Check(!recipe.required_foods.empty(), "Every recipe needs required foods");
        const int version = RecipeVersion(recipe.id);
        if (version == 1) ++v1;
        if (version == 2) ++v2;
        if (version == 3) ++v3;
        const Item plate = ExactPlate(recipe.id);
        Check(RecipeBook::Matches(plate, recipe.id), "Exact plate must match its own recipe: " + recipe.name);
        for (const Recipe& other : recipes) {
            if (other.id != recipe.id) {
                Check(!RecipeBook::Matches(plate, other.id),
                      "Exact plate must not match another recipe: " + recipe.name + " vs " + other.name);
            }
        }
        Item raw = plate;
        raw.foods[0].heat = HeatState::Raw;
        if (plate.foods[0].heat != HeatState::Raw) {
            Check(!RecipeBook::Matches(raw, recipe.id),
                  "Raw variant must not match a cooked recipe: " + recipe.name);
        }
        Item missing = plate;
        missing.foods.pop_back();
        Check(!RecipeBook::Matches(missing, recipe.id), "Missing ingredient must not match: " + recipe.name);
    }
    Check(v1 == 5 && v2 == 4 && v3 == 5, "Menu versions must be 5 v1, 4 v2 and 5 v3 recipes");
    Check(RecipeBook::Get(RecipeId::TomatoSoup).name == "学苑番茄汤", "v1 recipe name");
    Check(RecipeBook::Get(RecipeId::PorkChop).name == "同济大排", "v2 recipe name");
    Check(RecipeBook::Get(RecipeId::SakuraCake).name == "樱花糕", "v3 recipe name");
    Check(RecipeBook::Get(RecipeId::Xiaolongbao).points == 220 &&
              RecipeBook::Get(RecipeId::Qingtuan).points == 160,
          "v3 signature points must match the design doc");
    Check(RecipeBook::Get(RecipeId::PorkRice).required_foods.size() == 2 &&
              RecipeBook::Get(RecipeId::ScallionNoodles).required_foods.size() == 2,
          "Rice bowls and noodles combine two prepared foods");

    const KitchenLevel sunny = BuildLevel(LevelId::SunnyKitchen);
    const KitchenLevel island = BuildLevel(LevelId::IslandKitchen);
    const KitchenLevel night = BuildLevel(LevelId::NightMarket);
    const KitchenLevel jiading = BuildLevel(LevelId::JiadingCanteen);
    const KitchenLevel sakura = BuildLevel(LevelId::SakuraCanteen);
    Check(sunny.name == "学苑食堂" && island.name == "西苑食堂" && night.name == "同济夜宵档" &&
              jiading.name == "嘉定校区食堂" && sakura.name == "樱花食堂",
          "Five Tongji canteens must be named per the design doc");
    Check(sunny.target_score == 400 && sunny.duration_seconds == 180 && sunny.max_orders == 3,
          "Sunny canteen tuning");
    Check(island.target_score == 500 && island.duration_seconds == 210 && island.max_orders == 4,
          "Island canteen tuning");
    Check(night.target_score == 650 && night.order_seconds == 35 && night.max_orders == 4,
          "Night market tuning");
    Check(jiading.target_score == 550 && jiading.order_seconds == 60 && jiading.max_orders == 3,
          "Jiading canteen tuning");
    Check(sakura.target_score == 450 && sakura.order_seconds == 50 && sakura.spring_season,
          "Sakura canteen tuning");
    Check(LevelVersion(LevelId::SunnyKitchen) == 1 && LevelVersion(LevelId::IslandKitchen) == 1 &&
              LevelVersion(LevelId::NightMarket) == 1 && LevelVersion(LevelId::JiadingCanteen) == 2 &&
              LevelVersion(LevelId::SakuraCanteen) == 3,
          "Level versions must map to v1/v2/v3");
    for (const KitchenLevel* level : {&sunny, &island, &night, &jiading, &sakura}) {
        Check(level->stations.size() >= 10, "Each canteen needs a full station set");
        Check(level->spawn_points.size() >= 2, "Each canteen needs two spawn seats");
        for (RecipeId recipe : level->order_sequence) {
            Check(CanMakeRecipe(*level, recipe),
                  "Level " + level->name + " must be able to make " + RecipeBook::Get(recipe).name);
        }
        for (const Station& station : level->stations) {
            if (IsSourceStation(station.type)) {
                const Ingredient ingredient = SourceIngredient(station.type);
                Check(static_cast<int>(ingredient) >= static_cast<int>(Ingredient::Tomato) &&
                          static_cast<int>(ingredient) <= static_cast<int>(Ingredient::Sakura),
                      "Every source crate maps to a real ingredient");
            }
        }
    }
    Check(IsPrepStation(StationType::CuttingBoard) && IsPrepStation(StationType::Marinate) &&
              !IsPrepStation(StationType::Stove),
          "Prep station classification");
    Check(IsHeatedStation(StationType::Fryer) && IsHeatedStation(StationType::Braiser) &&
              IsHeatedStation(StationType::Steamer) && IsHeatedStation(StationType::NoodlePot) &&
              IsHeatedStation(StationType::SoyMilkMachine),
          "All heated stations must be classified as processors");
    Check(IngredientNeedsPrep(Ingredient::Tomato) && IngredientNeedsPrep(Ingredient::Flour) &&
              IngredientNeedsPrep(Ingredient::Scallion) && !IngredientNeedsPrep(Ingredient::PorkChop) &&
              !IngredientNeedsPrep(Ingredient::Rice) && !IngredientNeedsPrep(Ingredient::Sakura),
          "Prep requirements must follow the recipe table");
    Check(ProcessorSeconds(StationType::Marinate) == kMarinateSeconds &&
              ProcessorSeconds(StationType::Braiser) == kBraiseSeconds &&
              ProcessorSeconds(StationType::NoodlePot) == kBoilSeconds &&
              ProcessorSeconds(StationType::SoyMilkMachine) == kSoySeconds,
          "Processor timings");

    const KitchenLevel anniversary = LevelForSession(LevelId::SunnyKitchen, true);
    Check(anniversary.anniversary && anniversary.target_score == 460 &&
              std::abs(anniversary.order_seconds - 44.0F) < 0.01F,
          "1907 anniversary raises Sunny target and shortens orders");
    const KitchenLevel night_anniversary = LevelForSession(LevelId::NightMarket, true);
    Check(night_anniversary.target_score == 750 &&
              std::abs(night_anniversary.order_seconds - 28.0F) < 0.01F,
          "Night market anniversary orders clamp at 28 seconds");
    Check(!BuildLevel(LevelId::SunnyKitchen).anniversary &&
              !LevelForSession(LevelId::SunnyKitchen, false).anniversary,
          "Anniversary flag stays off by default");
}

void TestSunnyPipelineAndDelivery() {
    GameSession session(LevelId::SunnyKitchen, 1);
    Check(!session.Interact(0).accepted, "Lobby interaction must be rejected");
    Check(session.StartGame(0).accepted, "Single player starts without network");
    Check(session.orders().size() == 3, "Sunny canteen must show three orders");
    Check(session.orders()[0].id == 1 && session.orders()[0].recipe == RecipeId::TomatoSoup,
          "First order must be the signature tomato soup");
    Check(std::abs(session.orders()[0].initial_seconds - 55.0F) < 0.01F,
          "Sunny order window is 55 seconds");

    PlacePlate(session, 0, StationType::Assembly, 0);
    TakeIngredient(session, 0, StationType::TomatoSource);
    ProcessPrep(session, 0, StationType::CuttingBoard);
    const Item& chopped = *P(session, 0).held_item;
    Check(chopped.ingredient == Ingredient::Tomato && chopped.chopped &&
              chopped.heat == HeatState::Raw && chopped.contributors[0] && !chopped.contributors[1],
          "Chopping marks the ingredient as prepped and records seat 0");
    ProcessHeat(session, 0, StationType::Stove);
    MergeIntoPlate(session, 0, StationType::Assembly, 0);
    Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::TomatoSoup),
          "Prepared tomato on a plate matches tomato soup");
    const ActionResult served = Serve(session, 0);
    CheckOk(served, "Tomato soup delivery");
    Check(session.score() == 100 && !P(session, 0).held_item.has_value(),
          "Delivery awards exactly 100 and releases the held plate");
    Check(session.orders().size() == 3 && session.orders()[0].id == 2,
          "Only the matching order is removed and a new one is issued");

    const Item raw_tomato_plate = [] {
        Item item = Item::Plate();
        item.foods.push_back(Item::Food(Ingredient::Tomato));
        return item;
    }();
    Check(!RecipeBook::Matches(raw_tomato_plate, RecipeId::TomatoSoup),
          "Raw food cannot match a prepared recipe");
    Check(!RecipeBook::Matches(ExactPlate(RecipeId::TomatoSoup), RecipeId::FriedChicken),
          "Wrong ingredient cannot match another recipe");
    Check(!RecipeBook::Matches(ExactPlate(RecipeId::GardenVegetables), RecipeId::TomatoSoup),
          "Two-ingredient plate cannot match a single-ingredient recipe");
}

void TestHandsProcessingBurnAndRestart() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    TakeIngredient(session, 0, StationType::ChickenSource);
    const Item original = *P(session, 0).held_item;
    const int score = session.score();
    Check(InteractWith(session, 0, StationType::TomatoSource).code == RejectCode::HandsFull,
          "Cannot hold two ingredients");
    Check(P(session, 0).held_item->ingredient == original.ingredient && session.score() == score,
          "Rejected command cannot mutate hand or score");
    Check(InteractWith(session, 0, StationType::Stove).code == RejectCode::NotReady,
          "Heating must require prior chopping");
    Check(P(session, 0).held_item.has_value(), "Invalid stove operation cannot consume food");
    ProcessPrep(session, 0, StationType::CuttingBoard);
    PlaceOn(session, 0, StationType::Stove);
    Advance(session, 3.0F);
    session.SetPaused(0, true);
    const float level_time = session.remaining_seconds();
    const float order_time = session.orders().at(0).remaining_seconds;
    const int stove_index = StationIndex(session, StationType::Stove);
    const float processing_time = session.stations().at(static_cast<size_t>(stove_index)).elapsed;
    const Vec2 position = P(session, 0).position;
    session.Tick(20.0F);
    Check(session.remaining_seconds() == level_time &&
              session.orders().at(0).remaining_seconds == order_time,
          "Pause must freeze level and order timers");
    Check(session.stations().at(static_cast<size_t>(stove_index)).elapsed == processing_time &&
              P(session, 0).position.x == position.x,
          "Pause must freeze processing and player position");
    Check(!session.Interact(0).accepted && !session.SetDirection(0, 1, 0).accepted,
          "Pause must reject gameplay actions without side effects");
    session.SetPaused(0, false);
    Advance(session, 9.1F);  // 3.0 raw progress + 9.1 s: 4 s to cook, then 8 s to burn.
    TakeFrom(session, 0, StationType::Stove);
    Check(P(session, 0).held_item->IsBurnt(), "Food left after cooking must burn");
    Check(!Serve(session, 0).accepted && session.score() == 0, "Burnt food can never score");
    const ActionResult cleared = InteractWith(session, 0, StationType::Trash);
    CheckOk(cleared, "Trash must clear burnt items");
    Check(!P(session, 0).held_item.has_value(), "Trash must empty the hand");
    session.SetPaused(0, true);
    Check(!session.StartGame(0).accepted, "Game cannot be silently restarted while paused");
    Check(session.phase() == Phase::Paused, "Rejected start must keep the pause state");
    session.SetPaused(0, false);
    Advance(session, 180.0F);
    Check(session.phase() == Phase::Finished && !session.won(), "Level must finish with pass/fail result");
}

void TestCollisionsAndInvalidInput() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    const Station& board = session.stations().at(static_cast<size_t>(StationIndex(session, StationType::CuttingBoard)));
    const float board_edge = board.center.y - board.half_size.y - kPlayerRadius;
    MovePlayerTo(session, 0, board.center.x, board_edge - 12.0F);
    session.SetDirection(0, 0.0F, 1.0F);
    Advance(session, 1.0F);
    Check(P(session, 0).position.y <= board_edge + 0.01F, "Station collision must block crossing");
    const Rect& wall = session.level().walls.at(0);
    const float wall_edge = wall.center.y + wall.half_size.y + kPlayerRadius;
    MovePlayerTo(session, 0, 390, wall_edge + 40.0F);
    MovePlayerTo(session, 0, wall.center.x, wall_edge + 40.0F);
    session.SetDirection(0, 0.0F, -1.0F);
    Advance(session, 1.0F);
    Check(P(session, 0).position.y >= wall_edge - 0.01F, "Wall collision must block crossing");
    session.SetDirection(0, std::numeric_limits<float>::quiet_NaN(),
                        std::numeric_limits<float>::infinity());
    session.SetDirection(0, 100.0F, 100.0F);
    Advance(session, 0.1F);
    Check(std::isfinite(P(session, 0).position.x) && std::isfinite(P(session, 0).position.y),
          "Non-finite and oversized input cannot produce corrupt position");
    Check(!session.Interact(99).accepted, "Invalid player ID must be rejected");
    session.Reset();
    Check(session.score() == 0 && session.orders().empty() && session.phase() == Phase::Lobby,
          "Restart must reset score, orders and phase");
    Check(session.stations().size() == BuildLevel(LevelId::SunnyKitchen).stations.size(),
          "Restart must restore every workstation");
}

void TestOrderSequenceCycles() {
    const KitchenLevel level = BuildLevel(LevelId::SunnyKitchen);
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    const size_t capacity = static_cast<size_t>(level.max_orders);
    for (int round = 0; round < 2; ++round) {
        Advance(session, level.order_seconds + 1.0F);
        Check(session.orders().size() == capacity,
              "Expired orders must be replenished from cycled sequence");
        for (const Order& order : session.orders()) {
            Check(std::abs(order.initial_seconds - level.order_seconds) < 0.01F,
                  "Sunny orders use the level order window");
        }
    }
    const uint64_t newest = session.orders().back().id;
    Check(newest > level.order_sequence.size(),
          "Order sequence must cycle so a long level never runs out of orders");
    Check(session.phase() == Phase::Playing, "Order expiry must not end the level early");
}

void TestColdDishRules() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    PlacePlate(session, 0, StationType::Assembly, 0);
    TakeIngredient(session, 0, StationType::TomatoSource);
    Check(InteractWith(session, 0, StationType::Assembly, 0).code == RejectCode::NotReady,
          "Raw unchopped food cannot be plated");
    Check(P(session, 0).held_item.has_value(), "Rejected plating keeps the ingredient in hand");
    ProcessPrep(session, 0, StationType::CuttingBoard);
    MergeIntoPlate(session, 0, StationType::Assembly, 0);
    PlaceOn(session, 0, StationType::Assembly, 0);
    TakeIngredient(session, 0, StationType::OnionSource);
    ProcessPrep(session, 0, StationType::CuttingBoard);
    MergeIntoPlate(session, 0, StationType::Assembly, 0);
    Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::Salad),
          "Two chopped raw vegetables make the cold salad");
    Check(!RecipeBook::Matches(*P(session, 0).held_item, RecipeId::GardenVegetables),
          "Cold salad must not match the cooked vegetable dish");
    const ActionResult wrong = Serve(session, 0);
    Check(!wrong.accepted && wrong.code == RejectCode::OrderUnavailable && session.score() == 0,
          "Dish without a matching active order must be rejected");
    Check(P(session, 0).held_item.has_value(), "Rejected serving keeps the plate in hand");
}

void TestCoopTongjiBonus() {
    // Both seats contribute and stay online: 140 * 1.2 = 168.
    {
        GameSession session(LevelId::IslandKitchen, 2);
        session.SetConnected(1, true);
        Check(session.SetReady(0, true).accepted && session.SetReady(1, true).accepted,
              "Both seats must ready up");
        Check(session.StartGame(0).accepted, "Host starts the co-op round");
        Check(session.orders().size() == 4 && session.orders()[0].recipe == RecipeId::FriedChicken,
              "Island canteen starts with four orders");
        PlacePlate(session, 0, StationType::Assembly, 0);
        TakeIngredient(session, 0, StationType::ChickenSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 1);
        Check(P(session, 0).held_item->contributors[0] && !P(session, 0).held_item->contributors[1],
              "Seat 0 prep records only seat 0");
        PlaceOn(session, 0, StationType::Stove);
        Advance(session, kCookSeconds + 0.15F);
        TakeFrom(session, 1, StationType::Stove);
        Check(P(session, 1).held_item->heat == HeatState::Cooked &&
                  P(session, 1).held_item->contributors[0] && P(session, 1).held_item->contributors[1],
              "Seat 1 picking up the cooked food records both contributors");
        MergeIntoPlate(session, 1, StationType::Assembly, 0);
        Check(P(session, 1).held_item->contributors[0] && P(session, 1).held_item->contributors[1],
              "Plate must remember both contributors");
        const ActionResult served = Serve(session, 1);
        CheckOk(served, "Co-op delivery");
        Check(session.score() == 168, "Co-op bonus must award 140 * 1.2 = 168");
        Check(session.event_log().back().find("同舟共济 +20%") != std::string::npos,
              "Event log must mention 同舟共济 +20%");
    }
    // Both seats contribute, but the partner drops before serving: no bonus.
    {
        GameSession session(LevelId::SunnyKitchen, 2);
        session.SetConnected(1, true);
        session.SetReady(0, true);
        session.SetReady(1, true);
        session.StartGame(0);
        PlacePlate(session, 0, StationType::Assembly, 0);
        TakeIngredient(session, 0, StationType::TomatoSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        PlaceOn(session, 0, StationType::Stove);
        Advance(session, kCookSeconds + 0.15F);
        TakeFrom(session, 1, StationType::Stove);
        PlaceOn(session, 1, StationType::Assembly, 1);
        session.SetDirection(1, 0.0F, 0.0F);
        session.SetConnected(1, false);
        TakeFrom(session, 0, StationType::Assembly, 1);
        MergeIntoPlate(session, 0, StationType::Assembly, 0);
        Check(P(session, 0).held_item->contributors[0] && P(session, 0).held_item->contributors[1],
              "Both seats contributed before the partner dropped");
        const ActionResult served = Serve(session, 0);
        CheckOk(served, "Solo delivery after partner drop");
        Check(session.score() == 100, "Disconnected partner must cancel the co-op bonus");
        Check(session.event_log().back().find("同舟共济") == std::string::npos,
              "No co-op note when the partner is offline");
    }
    // Solo play never awards the co-op bonus (checked in TestSunnyPipelineAndDelivery).
}

void TestIslandSignatureDishes() {
    // Braised pork: pork belly -> cut -> braiser -> plate -> serve order #4.
    {
        GameSession session(LevelId::IslandKitchen, 1);
        session.StartGame(0);
        Check(session.orders().size() == 4 && session.orders()[3].recipe == RecipeId::BraisedPork,
              "Island canteen must list braised pork as order #4");
        PlacePlate(session, 0, StationType::Assembly, 0);
        TakeIngredient(session, 0, StationType::PorkBellySource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        ProcessHeat(session, 0, StationType::Braiser);
        MergeIntoPlate(session, 0, StationType::Assembly, 0);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::BraisedPork),
              "Pork belly cut and braised matches braised pork");
        const ActionResult served = Serve(session, 0);
        CheckOk(served, "Braised pork delivery");
        Check(session.score() == 240 && session.orders().size() == 4 && session.orders()[0].id == 1,
              "Braised pork awards 240 and removes only its order");
    }
    // Pork chop: marinate -> fryer -> plate; plus processor guard rails.
    {
        GameSession session(LevelId::IslandKitchen, 1);
        session.StartGame(0);
        PlacePlate(session, 0, StationType::Assembly, 0);
        TakeIngredient(session, 0, StationType::TomatoSource);
        Check(InteractWith(session, 0, StationType::Marinate).code == RejectCode::NotReady,
              "Marinate bar only accepts pork chop");
        Check(InteractWith(session, 0, StationType::Trash).accepted, "Trash clears rejected tomato");
        TakeIngredient(session, 0, StationType::PorkChopSource);
        Check(InteractWith(session, 0, StationType::CuttingBoard, 0).code == RejectCode::NotReady,
              "Pork chop must go to the marinate bar, not the cutting board");
        ProcessPrep(session, 0, StationType::Marinate);
        ProcessHeat(session, 0, StationType::Fryer);
        MergeIntoPlate(session, 0, StationType::Assembly, 0);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::PorkChop),
              "Marinated and fried pork chop matches the signature pork chop");
        const ActionResult pork_served = Serve(session, 0);
        CheckOk(pork_served, "Pork chop delivery");
        Check(session.score() == 180, "Pork chop awards 180");
        TakeIngredient(session, 0, StationType::ChickenSource);
        Check(InteractWith(session, 0, StationType::Fryer).code == RejectCode::NotReady,
              "Fryer requires prepped food");
        Check(InteractWith(session, 0, StationType::Trash).accepted, "Trash clears raw chicken");
        TakeIngredient(session, 0, StationType::PorkBellySource);
        Check(InteractWith(session, 0, StationType::Braiser).code == RejectCode::NotReady,
              "Braiser requires prepped food");
        Check(InteractWith(session, 0, StationType::Trash).accepted, "Trash clears raw pork belly");
    }
}

void TestJiadingSteamFrySoy() {
    // Xiaolongbao: flour + meat filling, both chopped then steamed -> serve order #1.
    {
        GameSession session(LevelId::JiadingCanteen, 1);
        session.StartGame(0);
        Check(session.orders().size() == 3 && session.orders()[0].recipe == RecipeId::Xiaolongbao,
              "Jiading canteen starts with xiaolongbao");
        Check(std::abs(session.orders()[0].initial_seconds - 60.0F) < 0.01F,
              "Xiaolongbao order uses the 60 second level window");
        PlacePlate(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::FlourSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        PlaceOn(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::MeatFillingSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::Xiaolongbao),
              "Chopped flour and filling steamed together match xiaolongbao");
        const ActionResult served = Serve(session, 0);
        CheckOk(served, "Xiaolongbao delivery");
        Check(session.score() == 220, "Xiaolongbao awards 220");
    }
    // Soy milk youtiao pipeline + soy milk machine guard.
    {
        GameSession session(LevelId::JiadingCanteen, 1);
        session.StartGame(0);
        PlacePlate(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::FlourSource);
        Check(InteractWith(session, 0, StationType::SoyMilkMachine).code == RejectCode::NotReady,
              "Soy milk machine only accepts soybean");
        Check(InteractWith(session, 0, StationType::Trash).accepted, "Trash clears rejected flour");
        TakeIngredient(session, 0, StationType::SoybeanSource);
        ProcessHeat(session, 0, StationType::SoyMilkMachine);
        Check(P(session, 0).held_item->ingredient == Ingredient::Soybean &&
                  P(session, 0).held_item->heat == HeatState::Cooked,
              "Soy milk machine turns soybean into cooked soy milk");
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        PlaceOn(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::FlourSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        ProcessHeat(session, 0, StationType::Fryer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::SoyMilkYoutiao),
              "Soy milk + fried dough stick matches the breakfast set");
        Check(!RecipeBook::Matches(*P(session, 0).held_item, RecipeId::Xiaolongbao),
              "Breakfast set must not match xiaolongbao");
    }
    // Pork rice and chicken rice: rice steams raw, pork chop marinates, chicken is cut.
    {
        GameSession session(LevelId::JiadingCanteen, 1);
        session.StartGame(0);
        PlacePlate(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::PorkChopSource);
        ProcessPrep(session, 0, StationType::Marinate);
        ProcessHeat(session, 0, StationType::Fryer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        PlaceOn(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::RiceSource);
        Check(InteractWith(session, 0, StationType::CuttingBoard, 0).code == RejectCode::NotReady,
              "Rice needs no chopping and must go straight to the steamer");
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::PorkRice),
              "Pork chop + steamed rice matches pork rice");
        const ActionResult served = Serve(session, 0);
        CheckOk(served, "Pork rice delivery");
        Check(session.score() == 260, "Pork rice awards 260");
        // The next issued order is chicken rice.
        Check(session.orders().size() == 3, "Order list is refilled after delivery");
        PlacePlate(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::ChickenSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        ProcessHeat(session, 0, StationType::Fryer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        PlaceOn(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::RiceSource);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::ChickenRice),
              "Fried chicken + steamed rice matches chicken rice");
        const ActionResult second = Serve(session, 0);
        CheckOk(second, "Chicken rice delivery");
        Check(session.score() == 460, "Pork rice 260 + chicken rice 200 = 460");
    }
}

void TestSakuraSeasonMenu() {
    {
        GameSession session(LevelId::SakuraCanteen, 1);
        Check(session.spring_season(), "Sakura canteen must be flagged as spring season");
        session.StartGame(0);
        Check(session.event_log().back().find("樱花季") != std::string::npos,
              "Spring season start must be announced in the event log");
        Check(session.orders().size() == 3 && session.orders()[0].recipe == RecipeId::Qingtuan,
              "Sakura canteen starts with qingtuan");
        Check(std::abs(session.orders()[0].initial_seconds - 50.0F) < 0.01F,
              "Qingtuan order uses the 50 second level window");
        PlacePlate(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::GlutinousFlourSource);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        PlaceOn(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::RedBeanSource);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::Qingtuan),
              "Steamed glutinous flour + red bean matches qingtuan");
        const ActionResult served = Serve(session, 0);
        CheckOk(served, "Qingtuan delivery");
        Check(session.score() == 160, "Qingtuan awards 160");
    }
    {
        GameSession session(LevelId::SakuraCanteen, 1);
        session.StartGame(0);
        PlacePlate(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::RiceFlourSource);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        PlaceOn(session, 0, StationType::Assembly, 1);
        TakeIngredient(session, 0, StationType::SakuraSource);
        ProcessHeat(session, 0, StationType::Steamer);
        MergeIntoPlate(session, 0, StationType::Assembly, 1);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::SakuraCake),
              "Steamed rice flour + sakura matches sakura cake");
        Check(!RecipeBook::Matches(*P(session, 0).held_item, RecipeId::Qingtuan),
              "Sakura cake must not match qingtuan");
    }
    {
        GameSession session(LevelId::SakuraCanteen, 1, true);
        Check(session.anniversary(), "Anniversary constructor flag must reach the session");
        session.StartGame(0);
        Check(session.level().target_score == 520 && session.level().spring_season,
              "Anniversary Sakura canteen keeps spring flag and raises target to 520");
        Check(std::abs(session.orders().at(0).initial_seconds - 40.0F) < 0.01F,
              "Anniversary Sakura order window shortens to 40 seconds");
        Check(session.event_log().back().find("校庆日") != std::string::npos,
              "Anniversary start must be announced in the event log");
    }
}

void TestNightMarketNoodles() {
    // Noodle pot guard rail.
    {
        GameSession session(LevelId::NightMarket, 1);
        session.StartGame(0);
        TakeIngredient(session, 0, StationType::ScallionSource);
        Check(InteractWith(session, 0, StationType::NoodlePot).code == RejectCode::NotReady,
              "Noodle pot only boils noodles");
        Check(InteractWith(session, 0, StationType::Trash).accepted, "Trash clears rejected scallion");
    }
    // Scallion noodles: noodles -> noodle pot, scallion -> cutting board, combine and serve.
    {
        GameSession session(LevelId::NightMarket, 1);
        session.StartGame(0);
        Check(session.orders().size() == 4 && session.orders()[0].recipe == RecipeId::ScallionNoodles,
              "Night market starts with scallion noodles");
        Check(std::abs(session.orders()[0].initial_seconds - 35.0F) < 0.01F,
              "Night market orders use the tight 35 second window");
        PlacePlate(session, 0, StationType::Assembly, 0);
        TakeIngredient(session, 0, StationType::ScallionSource);
        ProcessPrep(session, 0, StationType::CuttingBoard, 0);
        MergeIntoPlate(session, 0, StationType::Assembly, 0);
        PlaceOn(session, 0, StationType::Assembly, 0);
        TakeIngredient(session, 0, StationType::NoodleSource);
        ProcessHeat(session, 0, StationType::NoodlePot);
        MergeIntoPlate(session, 0, StationType::Assembly, 0);
        Check(RecipeBook::Matches(*P(session, 0).held_item, RecipeId::ScallionNoodles),
              "Boiled noodles + chopped scallion match scallion noodles");
        const ActionResult served = Serve(session, 0);
        CheckOk(served, "Scallion noodles delivery");
        Check(session.score() == 150, "Scallion noodles award 150");
    }
}

void TestProtocolAndRoomConcurrency() {
    GameSession session(LevelId::IslandKitchen, 1);
    session.StartGame(0);
    session.Tick(0.1F);
    const GameSnapshot snapshot = SnapshotFromJson(SnapshotToJson(session, 4));
    Check(snapshot.level_id == LevelId::IslandKitchen && snapshot.players.size() == 1 &&
              !snapshot.anniversary,
          "Snapshot round-trip preserves level, players and anniversary flag");
    Check(snapshot.stations.size() == BuildLevel(LevelId::IslandKitchen).stations.size(),
          "Snapshot preserves the second-map station layout");

    GameSession anniversary_session(LevelId::SakuraCanteen, 1, true);
    anniversary_session.StartGame(0);
    anniversary_session.Tick(0.1F);
    const Json anniversary_json = SnapshotToJson(anniversary_session, 3);
    const GameSnapshot anniversary_snapshot = SnapshotFromJson(anniversary_json);
    Check(anniversary_snapshot.anniversary && anniversary_snapshot.level_id == LevelId::SakuraCanteen &&
              anniversary_snapshot.target_score == 520,
          "Anniversary snapshot round-trip preserves level variant");
    Check(anniversary_snapshot.stations.size() == BuildLevel(LevelId::SakuraCanteen).stations.size(),
          "Sakura canteen station layout round-trips");
    Check(!anniversary_snapshot.orders.empty() &&
              std::abs(anniversary_snapshot.orders[0].initial_seconds - 40.0F) < 0.01F,
          "Anniversary order window survives the snapshot");

    Item contributed = Item::Food(Ingredient::Sakura);
    contributed.chopped = true;
    contributed.heat = HeatState::Cooked;
    contributed.contributors = {{true, true}};
    const Item decoded_item = ItemFromJson(ItemToJson(contributed));
    Check(decoded_item.ingredient == Ingredient::Sakura && decoded_item.chopped &&
              decoded_item.heat == HeatState::Cooked && decoded_item.contributors[0] &&
              decoded_item.contributors[1],
          "Item round-trip preserves ingredient, prep, heat and contributors");
    Json bad_item = ItemToJson(contributed);
    bad_item["ingredient"] = 99;
    CheckInvalid([&] { ItemFromJson(bad_item); }, "Invalid ingredient must be rejected");
    bad_item = ItemToJson(contributed);
    bad_item["heat"] = 5;
    CheckInvalid([&] { ItemFromJson(bad_item); }, "Invalid heat state must be rejected");
    bad_item = ItemToJson(contributed);
    bad_item["contributors"] = Json::array({true, true, true});
    CheckInvalid([&] { ItemFromJson(bad_item); }, "Overlong contributor list must be rejected");
    bad_item = ItemToJson(contributed);
    bad_item["contributors"] = Json::array({true, 1});
    CheckInvalid([&] { ItemFromJson(bad_item); }, "Non-boolean contributor must be rejected");

    CheckInvalid([] { DecodeMessage("{broken"); }, "Malformed JSON must be rejected");
    CheckInvalid([] { DecodeMessage("[]"); }, "Non-object packet must be rejected");
    CheckInvalid([] { DecodeMessage("{\"protocol\":999,\"type\":\"join\"}"); },
                 "Unknown protocol must be rejected");
    Json too_large = {{"type", "join"}, {"data", std::string(kMaxPacketBytes + 1, 'x')}};
    CheckInvalid([&] { EncodeMessage(too_large); }, "Oversized packet must be rejected");
    const std::string deep = "{\"type\":\"join\",\"data\":" +
        std::string(kMaxJsonNestingDepth + 1, '[') +
        std::string(kMaxJsonNestingDepth + 1, ']') + "}";
    CheckInvalid([&] { DecodeMessage(deep); },
                 "Excessively nested JSON must be rejected instead of exhausting the stack");
    Json brackets = {{"type", "join"}, {"name", std::string(200, '[')}};
    const Json parsed_brackets = DecodeMessage(EncodeMessage(brackets));
    Check(parsed_brackets.at("name") == brackets.at("name"),
          "Brackets inside JSON strings must not count toward nesting depth");
    Json command = CommandToJson({"interact", 1, 0, 0, false});
    command["x"] = std::numeric_limits<float>::quiet_NaN();
    CheckInvalid([&] { CommandFromJson(command); }, "NaN input must be rejected by finite-number checks");

    // Snapshot hardening: the UI derives roles, hit boxes and timers from the
    // host snapshot, so a tampered or corrupted payload must never slip through.
    const Json baseline = SnapshotToJson(session, 4);
    Json duplicated_players = baseline;
    duplicated_players["players"][0]["id"] = 1;
    CheckInvalid([&] { SnapshotFromJson(duplicated_players); },
                 "Snapshot must reject duplicate player ids");
    Json oversized_box = baseline;
    oversized_box["stations"][0]["hx"] = 999.0F;
    CheckInvalid([&] { SnapshotFromJson(oversized_box); },
                 "Snapshot must reject tampered station hit box");
    Json bad_level = baseline;
    bad_level["level"] = 6;
    CheckInvalid([&] { SnapshotFromJson(bad_level); }, "Snapshot must reject an unknown canteen id");
    Json bad_anniversary = baseline;
    bad_anniversary["anniversary"] = "yes";
    CheckInvalid([&] { SnapshotFromJson(bad_anniversary); },
                 "Snapshot must reject a non-boolean anniversary flag");
    Json wrong_station_count = baseline;
    wrong_station_count["stations"].erase(wrong_station_count["stations"].size() - 1);
    CheckInvalid([&] { SnapshotFromJson(wrong_station_count); },
                 "Snapshot must reject a station list that does not match the canteen");
    Check(!baseline["orders"].empty() && baseline["orders"][0]["initial"].get<float>() > 0.0F,
          "Playing snapshot must carry timed orders");
    Json reversed_timer = baseline;
    reversed_timer["orders"][0]["remaining"] = 500.0F;
    CheckInvalid([&] { SnapshotFromJson(reversed_timer); },
                 "Snapshot must reject an order whose remaining time exceeds its initial time");
    Json overlong_initial = baseline;
    overlong_initial["orders"][0]["initial"] = 120.0F;
    overlong_initial["orders"][0]["remaining"] = 60.0F;
    CheckInvalid([&] { SnapshotFromJson(overlong_initial); },
                 "Snapshot must reject an order initial time above the level order window");
    Json bad_recipe = baseline;
    bad_recipe["orders"][0]["recipe"] = 99;
    CheckInvalid([&] { SnapshotFromJson(bad_recipe); }, "Snapshot must reject an unknown recipe");
    Json bad_order_contributors = baseline;
    bad_order_contributors["orders"][0]["contributors"] = Json::array({true});
    CheckInvalid([&] { SnapshotFromJson(bad_order_contributors); },
                 "Snapshot must reject an order contributor list of the wrong length");
    Json negative_score = baseline;
    negative_score["score"] = -1;
    CheckInvalid([&] { SnapshotFromJson(negative_score); }, "Snapshot must reject a negative score");
    Json zero_order_id = baseline;
    zero_order_id["orders"][0]["id"] = 0;
    CheckInvalid([&] { SnapshotFromJson(zero_order_id); }, "Snapshot must reject a zero order id");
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
    // Re-lobby flow: both players ready up again and the host starts a new round.
    Check(room.Apply(0, {"ready", 1000, 0, 0, true}).accepted, "Host must ready again after restart");
    Check(room.Apply(1, {"ready", 1001, 0, 0, true}).accepted, "Guest must ready again after restart");
    Check(room.Apply(0, {"start", 1002, 0, 0, false}).accepted, "Room must start again after restart");
    Check(room.Snapshot().phase == Phase::Playing, "Restarted room must be playable again");
    room.MarkConnected(1, false);
    const GameSnapshot disconnected = room.Snapshot();
    Check(!disconnected.players[1].connected && disconnected.stations.size() > 0,
          "Disconnect state must be part of authoritative snapshot");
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

    // Anniversary rooms keep their variant through the authoritative snapshot.
    RoomController anniversary_room(LevelId::NightMarket, false, true);
    Check(anniversary_room.Snapshot().anniversary &&
              anniversary_room.Snapshot().level_id == LevelId::NightMarket &&
              anniversary_room.Snapshot().target_score == 750,
          "Anniversary room exposes the 1907 rule variant");
    Check(anniversary_room.Apply(0, {"start", 1, 0, 0, false}).accepted,
          "Anniversary solo room starts");
    const Json room_message = anniversary_room.SnapshotMessage();
    const GameSnapshot room_snapshot = SnapshotFromJson(room_message.at("snapshot"));
    Check(room_snapshot.anniversary && room_snapshot.target_score == 750 &&
              !room_snapshot.orders.empty() &&
              room_snapshot.orders[0].initial_seconds <= 28.01F,
          "Anniversary snapshot keeps the shortened order window");
}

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
        0,  // Ask the OS for a free loopback port so parallel CI runs do not collide.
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
        // Sleep outside the lock: the network thread needs messages_mutex to
        // deliver the acknowledgement we are waiting for.
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::lock_guard<std::mutex> lock(messages_mutex);
        for (const Json& value : messages) {
            acknowledged = acknowledged || (value.value("type", "") == "ack" &&
                                            value.value("accepted", false));
        }
    }
    Check(acknowledged, "LAN command must receive an authoritative acknowledgement");
    client.Stop();
    // The protocol rejects a token while the old seat is still marked online,
    // so wait until the host has observed the disconnect before reconnecting.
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
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"Tongji menu, recipes and five canteens", TestMenuAndRecipeBook},
        {"Sunny canteen pipeline and delivery", TestSunnyPipelineAndDelivery},
        {"Hands, processing, pause, burn and finish", TestHandsProcessingBurnAndRestart},
        {"Collisions and invalid input", TestCollisionsAndInvalidInput},
        {"Order sequence cycling", TestOrderSequenceCycles},
        {"Cold dish rules", TestColdDishRules},
        {"Tongji co-op bonus", TestCoopTongjiBonus},
        {"Island signature dishes", TestIslandSignatureDishes},
        {"Jiading steam, fry and soy milk", TestJiadingSteamFrySoy},
        {"Sakura season menu", TestSakuraSeasonMenu},
        {"Night market noodles", TestNightMarketNoodles},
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
