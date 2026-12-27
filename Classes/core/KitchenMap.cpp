#include "core/KitchenMap.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <queue>
#include <stdexcept>
#include <utility>

#include "core/Recipe.h"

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

// 90 × 72 台面。上排面坯紧邻烤箱，下排饮品与餐盘相邻，左侧为顾客窗口。
void AddSharedSources(std::vector<Station>* stations) {
  using T = StationType;
  *stations = {
      MakeStation(1, T::PorkChopSource, 100, 524),
      MakeStation(2, T::GreensSource, 190, 524),
      MakeStation(3, T::DoughSource, 280, 524),
      MakeStation(22, T::Oven, 370, 524),
      MakeStation(23, T::Staging, 460, 524),
      MakeStation(5, T::CuttingBoard, 550, 524),
      MakeStation(13, T::Staging, 640, 524),
      MakeStation(14, T::Soup, 730, 524),
      MakeStation(6, T::Stove, 820, 524),
      MakeStation(17, T::PlateSource, 910, 524),
      MakeStation(24, T::Wok, 1000, 524),
      MakeStation(19, T::Customer, 45, 345),
      MakeStation(25, T::Staging, 45, 273),
      MakeStation(9, T::Serving, 45, 201),
      MakeStation(4, T::PlateSource, 270, 60),
      MakeStation(12, T::Staging, 360, 60),
      MakeStation(8, T::Assembly, 450, 60),
      MakeStation(26, T::Mixer, 540, 60),
      MakeStation(20, T::TeaSource, 630, 60),
      MakeStation(21, T::Brewer, 720, 60),
      MakeStation(27, T::Assembly, 810, 60),
      MakeStation(33, T::Seasoning, 900, 60),
      MakeStation(7, T::Trash, 1040, 60),
  };
}

// 沿两个轴分别求到矩形的距离。投影落在矩形内的那一轴距离为零。
float EdgeDistanceSquared(const Vec2& position, const Station& station) {
  const float dx = std::max(
      std::abs(position.x - station.center.x) - station.half_size.x, 0.0F);
  const float dy = std::max(
      std::abs(position.y - station.center.y) - station.half_size.y, 0.0F);
  return dx * dx + dy * dy;
}

// 从成品反查每步加工。两道菜用同一种半成品时，两份都要计入灶具负载。
// 深度上限防止误把某个工序的产物写成自身原料时无限递归。
int CookerUses(Ingredient ingredient, StationType type, int depth = 0) {
  if (depth > 32 || ingredient == Ingredient::None ||
      ingredient == Ingredient::Burnt) {
    return 0;
  }
  int uses = 0;
  for (const Process& process : Processes()) {
    if (process.output != ingredient) {
      continue;
    }
    if (process.station == type) {
      ++uses;
    }
    uses += CookerUses(process.first, type, depth + 1);
    if (process.second != Ingredient::None) {
      uses += CookerUses(process.second, type, depth + 1);
    }
  }
  return uses;
}

// 平局时顺序靠前的灶具优先，保证同一份菜单总是生成同一套厨房。
StationType PrimaryCooker(const std::vector<RecipeId>& menu) {
  using T = StationType;
  static constexpr T kCookerPriority[]{T::Stove,      T::Wok,     T::Fryer,
                                       T::Soup,       T::Steamer, T::Oven,
                                       T::RiceCooker, T::Glaze,   T::Brewer};
  T best = T::Staging;
  int best_uses = 0;
  for (T type : kCookerPriority) {
    int uses = 0;
    for (RecipeId id : menu) {
      for (const Item& food : RecipeBook::Get(id).required_foods) {
        uses += CookerUses(food.ingredient, type);
      }
    }
    if (uses > best_uses) {
      best_uses = uses;
      best = type;
    }
  }
  return best;
}

// 菜单已校验为非空。先把均价四舍五入到整数元，再乘五，最后套用校区上限。
int TargetRevenueForMenu(const std::vector<RecipeId>& menu, int limit) {
  int sum = 0;
  for (RecipeId id : menu) {
    sum += RecipeBook::Get(id).price;
  }
  const int count = static_cast<int>(menu.size());
  return std::min(limit, 5 * ((sum + count / 2) / count));
}

// 只用原地图的空台补设备，不移动原料箱、通道、餐盘架和交接窗口。
void AddExtraEquipment(KitchenLevel& level) {
  using T = StationType;
  auto count = [&](T type) {
    return std::count_if(level.stations.begin(), level.stations.end(),
                         [type](const Station& s) { return s.type == type; });
  };
  auto reserve = [&](int id, T type) {
    for (auto& station : level.stations) {
      if (station.id == id && station.type == T::Staging) {
        station.type = type;
        return;
      }
    }
  };
  const T primary = PrimaryCooker(level.order_sequence);
  if (primary != T::Staging && count(primary) == 1) {
    switch (primary) {
      case T::Fryer:
      case T::Glaze:
        reserve(16, primary);
        break;
      case T::Steamer:
        reserve(31, primary);
        break;
      case T::RiceCooker:
        reserve(38, primary);
        break;
      case T::Brewer:
        reserve(12, primary);
        break;
      case T::Oven:
        reserve(23, primary);
        break;
      default:
        reserve(13, primary);
        break;
    }
  }
  // 备用烤箱占用 23 号位时，把砧板放到 13 号位，避免争用同一台面。
  if (count(T::CuttingBoard) == 2) {
    reserve(primary == T::Oven ? 13 : 23, T::CuttingBoard);
  }
}

}  // namespace

bool IsWalkable(const KitchenLevel& level, const Vec2& position,
                float clearance) {
  const float radius = kPlayerRadius + clearance;
  if (!std::isfinite(position.x) || !std::isfinite(position.y) ||
      position.x < radius || position.y < radius ||
      position.x > level.world_size.x - radius ||
      position.y > level.world_size.y - radius) {
    return false;
  }
  // 障碍物沿两轴各扩大一个半径后，角色中心可作为点做矩形检测。
  auto overlaps = [&position, radius](const Vec2& center,
                                      const Vec2& half_size) {
    return std::abs(position.x - center.x) < half_size.x + radius &&
           std::abs(position.y - center.y) < half_size.y + radius;
  };
  for (const Rect& wall : level.walls) {
    if (overlaps(wall.center, wall.half_size)) {
      return false;
    }
  }
  for (const Station& station : level.stations) {
    if (overlaps(station.center, station.half_size)) {
      return false;
    }
  }
  return true;
}

const Station* NearestStation(const Player& player,
                              const std::vector<Station>& stations) {
  if (!player.connected || !std::isfinite(player.position.x) ||
      !std::isfinite(player.position.y)) {
    return nullptr;
  }
  const Station* best = nullptr;
  float best_distance = 0.0F;
  for (const Station& station : stations) {
    if (EdgeDistanceSquared(player.position, station) >
        kInteractRange * kInteractRange) {
      continue;
    }

    // 先按边缘判定可达，再按中心距离选最近者。完全等距时用编号消除遍历顺序的影响。
    const float distance = DistanceSquared(player.position, station.center);
    if (!best || distance < best_distance ||
        (distance == best_distance && station.id < best->id)) {
      best = &station;
      best_distance = distance;
    }
  }
  return best;
}

std::vector<Vec2> RouteToStation(const KitchenLevel& level,
                                 const Player& player, int station_id) {
  if (!player.connected || !IsWalkable(level, player.position)) {
    return {};
  }
  const auto target = std::find_if(
      level.stations.begin(), level.stations.end(),
      [station_id](const Station& s) { return s.id == station_id; });
  if (target == level.stations.end() ||
      NearestStation(player, level.stations) == &*target) {
    return {};
  }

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
  std::vector<int> previous(static_cast<std::size_t>(cols * rows), -1);
  std::queue<int> frontier;
  previous[start] = start;
  frontier.push(start);
  constexpr std::pair<int, int> kDirections[]{{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  Player probe;
  // 相连台面之间没有空隙。折点可能提前 3 单位结束，停在分界线会误选隔壁格。
  // 用误差范围的四角试选工位，确保停下按交互键时仍能选中点击的目标。
  auto stable_target = [&](Player at) {
    const Vec2 center = at.position;
    for (float dx : {-kMargin, kMargin}) {
      for (float dy : {-kMargin, kMargin}) {
        at.position = center + Vec2{dx, dy};
        if (NearestStation(at, level.stations) != &*target) {
          return false;
        }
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
    if (clear &&
        EdgeDistanceSquared(probe.position, *target) <= kReach * kReach &&
        stable_target(probe)) {
      // 相邻下标差为 ±1 或 ±cols。沿前驱回溯，只保留终点与方向发生变化的位置。
      std::vector<Vec2> route;
      int next = -1;
      for (int at = current; at != start; at = previous[at]) {
        if (next == -1 || next - at != at - previous[at]) {
          route.push_back(point(at));
        }
        next = at;
      }
      std::reverse(route.begin(), route.end());
      return route;
    }
    for (const auto& [dx, dy] : kDirections) {
      const int x = current % cols + dx;
      const int y = current / cols + dy;
      if (x < 0 || x >= cols || y < 0 || y >= rows) {
        continue;
      }
      const int neighbor = y * cols + x;
      if (previous[neighbor] != -1) {
        continue;
      }
      // 手动贴墙后允许先走出狭窄位置。到达宽敞区域后始终与障碍多隔 5 单位。
      if (!IsWalkable(level, point(neighbor), clear ? kMargin : 0.0F)) {
        continue;
      }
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
    return ingredient == Ingredient::Burnt;
  }
  // 食材查询自己的火候，餐盘将查询委托给所含食材，空盘自然返回 false。
  return std::any_of(foods.begin(), foods.end(),
                     [](const Item& food) { return food.IsBurnt(); });
}

std::vector<RecipeId> CampusMenu(LevelId id) {
  using R = RecipeId;
  if (id == LevelId::SunnyKitchen) {
    return {R::BraisedChop, R::TomatoEgg, R::AlumniCombo,
            R::OilNoodles,  R::MilkTea,   R::Toast};
  }
  if (id == LevelId::IslandKitchen) {
    return {R::SeaweedWing, R::SweetRibs, R::NanchangNoodles, R::SoyEgg,
            R::MilkTea,     R::Toast,     R::TeaSet,          R::ChopBun};
  }
  throw std::invalid_argument("Unknown kitchen level");
}

bool ValidDailyMenu(LevelId id, const std::vector<RecipeId>& menu) {
  if (menu.empty()) {
    return false;
  }
  std::vector<RecipeId> campus;
  try {
    campus = CampusMenu(id);
  } catch (const std::invalid_argument&) {
    return false;
  }
  for (std::size_t i = 0; i < menu.size(); ++i) {
    if (std::find(campus.begin(), campus.end(), menu[i]) == campus.end()) {
      return false;
    }
    if (std::find(menu.begin(), menu.begin() + i, menu[i]) !=
        menu.begin() + i) {
      return false;
    }
  }
  // 自选菜单为 1–4 道。未指定菜单的规则测试与旧调用沿用完整校区菜单。
  return menu.size() <= 4 || menu.size() == campus.size();
}

std::vector<StationType> RequiredStationTypes(
    const std::vector<RecipeId>& menu) {
  std::vector<StationType> required;
  auto add = [&required](StationType type) {
    if (std::find(required.begin(), required.end(), type) == required.end()) {
      required.push_back(type);
    }
  };
  // 这里只判断需要哪些设备。与 CookerUses 不同，共用的半成品只须展开一次。
  std::vector<Ingredient> visited;
  std::function<void(Ingredient)> need = [&](Ingredient ingredient) {
    if (ingredient == Ingredient::None || ingredient == Ingredient::Burnt) {
      return;
    }
    if (std::find(visited.begin(), visited.end(), ingredient) !=
        visited.end()) {
      return;
    }
    visited.push_back(ingredient);
    bool produced = false;
    for (const Process& process : Processes()) {
      if (process.output != ingredient) {
        continue;
      }
      produced = true;
      add(process.station);
      need(process.first);
      if (process.second != Ingredient::None) {
        need(process.second);
      }
    }
    if (!produced) {
      for (int value = 0; value <= static_cast<int>(StationType::Seasoning);
           ++value) {
        const auto type = static_cast<StationType>(value);
        if (Supply(type) == ingredient) {
          add(type);
        }
      }
    }
  };
  for (RecipeId id : menu) {
    const Recipe& recipe = RecipeBook::Get(id);
    for (const Item& food : recipe.required_foods) {
      need(food.ingredient);
    }
    const bool direct =
        recipe.required_foods.size() == 1 &&
        RecipeBook::Matches(
            Item::Food(recipe.required_foods.front().ingredient), recipe.id);
    if (!direct) {
      add(StationType::PlateSource);
      add(StationType::Assembly);
    }
  }
  return required;
}

KitchenLevel BuildLevel(LevelId id) { return BuildLevel(id, CampusMenu(id)); }

KitchenLevel BuildLevel(LevelId id, const std::vector<RecipeId>& menu) {
  if (id != LevelId::SunnyKitchen && id != LevelId::IslandKitchen) {
    throw std::invalid_argument("Unknown kitchen level");
  }
  if (!ValidDailyMenu(id, menu)) {
    throw std::invalid_argument("Invalid daily menu");
  }
  KitchenLevel level;
  level.id = id;
  level.order_sequence = menu;
  AddSharedSources(&level.stations);
  level.walls = {{{27.5f, 524}, {27.5f, 36}}, {{1082.5f, 524}, {37.5f, 36}}};
  using T = StationType;
  using R = RecipeId;
  if (id == LevelId::SunnyKitchen) {
    level.name = "学苑食堂";
    level.target_revenue = 40;
    level.mission_recipe = R::AlumniCombo;
    level.mission_name = "校友返校";
    level.mission_note = "走过国立柱，还想吃大排配青菜。";
    level.stations.insert(level.stations.end(),
                          {
                              MakeStation(34, T::TomatoSource, 90, 60),
                              MakeStation(35, T::EggSource, 180, 60),
                              MakeStation(36, T::RiceSource, 1075, 398),
                              MakeStation(37, T::RiceCooker, 1075, 326),
                              MakeStation(11, T::CuttingBoard, 1075, 254),
                              MakeStation(38, T::Staging, 1075, 182),
                              MakeStation(15, T::Staging, 380, 290),
                              MakeStation(10, T::Assembly, 470, 290),
                              MakeStation(16, T::Staging, 560, 290),
                              MakeStation(28, T::Assembly, 650, 290),
                              MakeStation(29, T::Staging, 740, 290),
                          });
    level.spawn_points = {{390, 420}, {390, 160}};
  } else if (id == LevelId::IslandKitchen) {
    level.name = "秋谷苑";
    level.target_revenue = 55;
    level.duration_seconds = 210.0F;
    level.max_orders = 4;
    level.mission_recipe = R::NanchangNoodles;
    level.mission_name = "图书馆夜读";
    level.mission_note = "刚从嘉图出来，来碗南昌炒面！";
    // 双岛分别提供烘焙和切配，靠走道的每一侧都有能交接的格子。
    level.stations.insert(level.stations.end(),
                          {
                              MakeStation(11, T::CuttingBoard, 355, 326),
                              MakeStation(15, T::Staging, 445, 326),
                              MakeStation(16, T::Staging, 355, 254),
                              MakeStation(10, T::Assembly, 445, 254),
                              MakeStation(28, T::Staging, 675, 326),
                              MakeStation(29, T::Oven, 765, 326),
                              MakeStation(30, T::Assembly, 675, 254),
                              MakeStation(31, T::Staging, 765, 254),
                              MakeStation(32, T::Brewer, 1075, 420),
                              MakeStation(34, T::WingSource, 90, 60),
                              MakeStation(35, T::RibSource, 180, 60),
                              MakeStation(36, T::MinceSource, 1075, 348),
                              MakeStation(37, T::EggSource, 1075, 276),
                              MakeStation(38, T::Steamer, 1075, 204),
                              MakeStation(39, T::Fryer, 265, 326),
                              MakeStation(40, T::Glaze, 265, 254),
                          });
    level.spawn_points = {{235, 414}, {880, 163}};
  }
  const auto required = RequiredStationTypes(menu);
  for (Station& station : level.stations) {
    const bool structural =
        station.type == T::Customer || station.type == T::Serving ||
        station.type == T::Trash || station.type == T::Staging;
    if (!structural && std::find(required.begin(), required.end(),
                                 station.type) == required.end()) {
      station.type = T::Staging;
    }
  }
  AddExtraEquipment(level);
  level.target_revenue = TargetRevenueForMenu(menu, level.target_revenue);
  return level;
}

std::string IngredientName(const Ingredient& ingredient) {
  static constexpr const char* kIngredientNames[] = {
      "大排",     "青菜",     "面坯",     "茶底",     "番茄",       "鸡蛋",
      "大米",     "鸡翅",     "小排",     "肉糜",     "拍松大排",   "切好青菜",
      "切面",     "番茄块",   "改刀鸡翅", "小排段",   "蛋液",       "肉饼蛋液",
      "熟面",     "烫青菜",   "炸鸡翅",   "酥炸小排", "蒸好肉饼蛋", "熟大排",
      "油泼面",   "番茄炒蛋", "南昌炒面", "米饭",     "海苔鸡翅",   "糖醋小排",
      "肉饼蒸蛋", "奶茶",     "烤面包",   "焦物"};
  static_assert(sizeof(kIngredientNames) / sizeof(*kIngredientNames) ==
                std::size_t(Ingredient::None));
  return std::size_t(ingredient) < std::size_t(Ingredient::None)
             ? kIngredientNames[std::size_t(ingredient)]
             : "无";
}

std::string StationName(StationType type) {
  switch (type) {
    case StationType::PorkChopSource:
      return "大排箱";
    case StationType::GreensSource:
      return "青菜箱";
    case StationType::DoughSource:
      return "面坯箱";
    case StationType::PlateSource:
      return "餐盘架";
    case StationType::CuttingBoard:
      return "切配台";
    case StationType::Stove:
      return "炉灶";
    case StationType::Assembly:
      return "装盘台";
    case StationType::Serving:
      return "出餐口";
    case StationType::Trash:
      return "回收桶";
    case StationType::Staging:
      return "备料台";
    case StationType::Customer:
      return "接单口";
    case StationType::TeaSource:
      return "茶底箱";
    case StationType::Brewer:
      return "饮料机";
    case StationType::Oven:
      return "烤箱";
    case StationType::TomatoSource:
      return "番茄箱";
    case StationType::EggSource:
      return "鸡蛋箱";
    case StationType::RiceSource:
      return "大米箱";
    case StationType::WingSource:
      return "鸡翅箱";
    case StationType::RibSource:
      return "小排箱";
    case StationType::MinceSource:
      return "肉糜箱";
    case StationType::Mixer:
      return "调理台";
    case StationType::Soup:
      return "汤锅";
    case StationType::Wok:
      return "炒锅";
    case StationType::RiceCooker:
      return "电饭煲";
    case StationType::Fryer:
      return "油炸锅";
    case StationType::Glaze:
      return "糖醋锅";
    case StationType::Steamer:
      return "蒸笼";
    case StationType::Seasoning:
      return "调味台";
  }
  return "工位";
}

}  // namespace kitchen
