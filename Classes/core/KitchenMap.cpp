#include "KitchenMap.h"

#include <queue>
#include <stdexcept>

namespace kitchen {

namespace {

// 集中设置工位的可变参数。宽高等共用属性采用 Station 的默认值。
Station MakeStation(int id, StationType type, float x, float y) {
    Station station;
    station.id = id;
    station.type = type;
    station.center = {x, y};
    return station;
}

// 110 × 88 的连续台面，台后到外墙不足一个角色宽，避免误入窄缝。
void AddSharedSources(std::vector<Station>* stations) {
    stations->push_back(MakeStation(1, StationType::PorkChopSource, 110, 521));
    stations->push_back(MakeStation(2, StationType::GreensSource, 220, 521));
    stations->push_back(MakeStation(3, StationType::DoughSource, 330, 521));
    stations->push_back(MakeStation(4, StationType::PlateSource, 270, 59));
    stations->push_back(MakeStation(5, StationType::CuttingBoard, 550, 521));
    stations->push_back(MakeStation(6, StationType::Stove, 770, 521));
    stations->push_back(MakeStation(7, StationType::Trash, 1040, 59));
    stations->push_back(MakeStation(8, StationType::Assembly, 490, 59));
    stations->push_back(MakeStation(12, StationType::Staging, 380, 59));
    stations->push_back(MakeStation(13, StationType::Staging, 660, 521));
    stations->push_back(MakeStation(14, StationType::Stove, 880, 521));
}

// 沿两个轴分别求到矩形的距离。投影落在矩形内的那一轴距离为零。
float EdgeDistanceSquared(const Vec2& position, const Station& station) {
    const float dx = std::max(std::abs(position.x - station.center.x) - station.half_size.x, 0.0F);
    const float dy = std::max(std::abs(position.y - station.center.y) - station.half_size.y, 0.0F);
    return dx * dx + dy * dy;
}

}  // namespace

bool Station::IsProcessing() const {
    if (!item || item->kind != ItemKind::Food) return false;
    return (type == StationType::CuttingBoard && !item->chopped) ||
           (type == StationType::Stove && item->heat == HeatState::Raw);
}

bool IsWalkable(const KitchenLevel& level, const Vec2& position, float clearance) {
    const float radius = kPlayerRadius + clearance;
    if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
        position.x < radius || position.y < radius ||
        position.x > level.world_size.x - radius || position.y > level.world_size.y - radius) {
        return false;
    }
    // 障碍物沿两轴各扩大一个半径后，角色中心可作为点做矩形检测。
    auto overlaps = [&position, radius](const Vec2& center, const Vec2& half_size) {
        return std::abs(position.x - center.x) < half_size.x + radius &&
               std::abs(position.y - center.y) < half_size.y + radius;
    };
    for (const Rect& wall : level.walls) {
        if (overlaps(wall.center, wall.half_size)) return false;
    }
    for (const Station& station : level.stations) {
        if (overlaps(station.center, station.half_size)) return false;
    }
    return true;
}

const Station* NearestStation(const Player& player, const std::vector<Station>& stations) {
    if (!player.connected || !std::isfinite(player.position.x) || !std::isfinite(player.position.y)) {
        return nullptr;
    }
    const Station* best = nullptr;
    float best_distance = 0.0F;
    for (const Station& station : stations) {
        if (EdgeDistanceSquared(player.position, station) > kInteractRange * kInteractRange) continue;

        // 先按边缘判定可达，再按中心距离选最近者。完全等距时用编号消除遍历顺序的影响。
        const float distance = DistanceSquared(player.position, station.center);
        if (!best || distance < best_distance || (distance == best_distance && station.id < best->id)) {
            best = &station;
            best_distance = distance;
        }
    }
    return best;
}

std::vector<Vec2> RouteToStation(const KitchenLevel& level, const Player& player, int station_id) {
    if (!player.connected || !IsWalkable(level, player.position)) return {};
    const auto target = std::find_if(level.stations.begin(), level.stations.end(),
                                     [station_id](const Station& s) { return s.id == station_id; });
    if (target == level.stations.end() || NearestStation(player, level.stations) == &*target) return {};

    // 以玩家实际位置对齐网格，第一步就沿轴行走。8 小于碰撞盒最小宽度，
    // 四向相邻的两个合法格点之间不会跨过墙体，也不会沿对角线切过墙角。
    constexpr float kStep = 8.0F;
    constexpr float kMargin = 5.0F;
    constexpr float kReach = kInteractRange - kMargin;
    const int cols = static_cast<int>(level.world_size.x / kStep) + 1;
    const int rows = static_cast<int>(level.world_size.y / kStep) + 1;
    const int start_x = static_cast<int>(player.position.x / kStep);
    const int start_y = static_cast<int>(player.position.y / kStep);
    const int start = start_y * cols + start_x;
    auto point = [&](int index) {
        return player.position + Vec2{(index % cols - start_x) * kStep,
                                      (index / cols - start_y) * kStep};
    };

    // 等长边用广度优先搜索。首次入队即记录前驱，一个格点至多入队一次。
    std::vector<int> previous(static_cast<size_t>(cols * rows), -1);
    std::queue<int> frontier;
    previous[start] = start;
    frontier.push(start);
    constexpr std::pair<int, int> directions[]{{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    Player probe;
    // 相连台面之间没有空隙。折点可能提前 3 单位结束，停在分界线会误选隔壁格。
    auto stableTarget = [&](Player at) {
        const Vec2 center = at.position;
        for (float dx : {-kMargin, kMargin}) {
            for (float dy : {-kMargin, kMargin}) {
                at.position = center + Vec2{dx, dy};
                if (NearestStation(at, level.stations) != &*target) return false;
            }
        }
        return true;
    };
    while (!frontier.empty()) {
        const int current = frontier.front();
        frontier.pop();
        probe.position = point(current);
        const bool clear = IsWalkable(level, probe.position, kMargin);
        // 终点在可交互范围内再深入 5 单位，给移动时提前切换折点留出误差。
        if (clear && EdgeDistanceSquared(probe.position, *target) <= kReach * kReach &&
            stableTarget(probe)) {
            // 相邻下标差为 ±1 或 ±cols。沿前驱回溯，只保留终点与方向发生变化的位置。
            std::vector<Vec2> route;
            int next = -1;
            for (int at = current; at != start; at = previous[at]) {
                if (next == -1 || next - at != at - previous[at]) route.push_back(point(at));
                next = at;
            }
            std::reverse(route.begin(), route.end());
            return route;
        }
        for (const auto& [dx, dy] : directions) {
            const int x = current % cols + dx;
            const int y = current / cols + dy;
            if (x < 0 || x >= cols || y < 0 || y >= rows) continue;
            const int neighbor = y * cols + x;
            if (previous[neighbor] != -1) continue;
            // 手动贴墙后允许先走出狭窄位置。到达宽敞区域后始终与障碍多隔 5 单位。
            if (!IsWalkable(level, point(neighbor), clear ? kMargin : 0.0F)) continue;
            previous[neighbor] = current;
            frontier.push(neighbor);
        }
    }
    return {};
}

Item Item::Food(Ingredient value) {
    Item item;
    item.kind = ItemKind::Food;
    item.ingredient = value;
    return item;
}

Item Item::Plate() {
    Item item;
    item.kind = ItemKind::Plate;
    return item;
}

bool Item::IsBurnt() const {
    if (kind == ItemKind::Food) {
        return heat == HeatState::Burnt;
    }
    // 食材查询自己的火候，餐盘将查询委托给所含食材，空盘自然返回 false。
    return std::any_of(foods.begin(), foods.end(), [](const Item& food) {
        return food.IsBurnt();
    });
}

KitchenLevel BuildLevel(LevelId id) {
    KitchenLevel level;
    level.id = id;
    AddSharedSources(&level.stations);
    // 三处花箱收住两端窄缝，和玩家、寻路、绘制共用边界。
    level.walls = {{{27.5f, 521}, {27.5f, 44}}, {{1065, 521}, {55, 44}}, {{55, 59}, {55, 44}}};
    if (id == LevelId::SunnyKitchen) {
        // 四平路校区 · 开放动线，三张订单，单个中央长台。
        level.name = "学苑食堂";
        level.target_score = 400;
        level.mission_recipe = RecipeId::AlumniCombo;
        level.mission_name = "校友返校";
        level.mission_note = "走过国立柱，还想吃大排配青菜。";
        level.order_sequence = {RecipeId::BraisedChop, RecipeId::OilNoodles,
                                RecipeId::AlumniCombo, RecipeId::NanchangNoodles};
        // 两侧备料格可跨岛交接，中间直接装盘。
        level.stations.push_back(MakeStation(9, StationType::Serving, 820, 59));
        level.stations.push_back(MakeStation(10, StationType::Assembly, 560, 290));
        level.stations.push_back(MakeStation(15, StationType::Staging, 450, 290));
        level.stations.push_back(MakeStation(16, StationType::Staging, 670, 290));
        level.stations.push_back(MakeStation(17, StationType::PlateSource, 710, 59));
        level.spawn_points = {{390, 420}, {390, 160}};
    } else if (id == LevelId::IslandKitchen) {
        // 嘉定校区 · 双岛分流，双切配台，首批四单含两份校友套餐。
        level.name = "秋谷苑";
        level.target_score = 500;
        level.duration_seconds = 210.0F;
        level.order_seconds = 65.0F;
        level.max_orders = 4;
        level.mission_recipe = RecipeId::NanchangNoodles;
        level.mission_name = "图书馆夜读";
        level.mission_note = "刚从嘉图出来，来碗南昌炒面！";
        level.order_sequence = {RecipeId::AlumniCombo, RecipeId::NanchangNoodles,
                                RecipeId::BraisedChop, RecipeId::AlumniCombo, RecipeId::OilNoodles};
        // 嘉定两列岛台间留 130 单位通道，南侧副切配台可独立开工。
        level.stations.push_back(MakeStation(9, StationType::Serving, 1010, 360));
        level.stations.push_back(MakeStation(10, StationType::Assembly, 730, 246));
        level.stations.push_back(MakeStation(11, StationType::CuttingBoard, 710, 59));
        level.stations.push_back(MakeStation(15, StationType::Staging, 490, 334));
        level.stations.push_back(MakeStation(16, StationType::Staging, 490, 246));
        level.stations.push_back(MakeStation(17, StationType::Staging, 730, 334));
        level.stations.push_back(MakeStation(18, StationType::PlateSource, 820, 59));
        level.spawn_points = {{155, 300}, {310, 300}};
    } else {
        throw std::invalid_argument("Unknown kitchen level");
    }
    return level;
}

std::string IngredientName(const Ingredient& ingredient) {
    switch (ingredient) {
        case Ingredient::PorkChop: return "大排";
        case Ingredient::Greens: return "青菜";
        case Ingredient::Dough: return "面坯";
    }
    return "未知食材";
}

std::string StationName(StationType type) {
    switch (type) {
        case StationType::PorkChopSource: return "大排箱";
        case StationType::GreensSource: return "青菜箱";
        case StationType::DoughSource: return "面坯箱";
        case StationType::PlateSource: return "餐盘架";
        case StationType::CuttingBoard: return "切配台";
        case StationType::Stove: return "炉灶";
        case StationType::Assembly: return "装盘台";
        case StationType::Serving: return "出餐口";
        case StationType::Trash: return "回收桶";
        case StationType::Staging: return "备料台";
    }
    return "工位";
}

std::string HeatName(const HeatState& heat) {
    switch (heat) {
        case HeatState::Raw: return "生";
        case HeatState::Cooked: return "熟";
        case HeatState::Burnt: return "焦";
    }
    return "未知";
}

}  // namespace kitchen
