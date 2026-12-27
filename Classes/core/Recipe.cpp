#include "core/Recipe.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

#include "core/KitchenMap.h"

namespace kitchen {
using I = Ingredient;
using T = StationType;
using R = RecipeId;

Ingredient Supply(T station) {
  switch (station) {
    case T::PorkChopSource:
      return I::PorkChop;
    case T::GreensSource:
      return I::Greens;
    case T::DoughSource:
      return I::Dough;
    case T::TeaSource:
      return I::Tea;
    case T::TomatoSource:
      return I::Tomato;
    case T::EggSource:
      return I::Egg;
    case T::RiceSource:
      return I::Rice;
    case T::WingSource:
      return I::Wing;
    case T::RibSource:
      return I::Rib;
    case T::MinceSource:
      return I::Mince;
    default:
      return I::None;
  }
}

const std::vector<Process>& Processes() {
  static const std::vector<Process> kProcesses{
      {T::CuttingBoard, I::PorkChop, I::None, I::Tenderized, kCutSeconds, 0,
       "拍松"},
      {T::CuttingBoard, I::Greens, I::None, I::CutGreens, kCutSeconds, 0,
       "切菜"},
      {T::CuttingBoard, I::Dough, I::None, I::Noodles, kCutSeconds, 0, "切面"},
      {T::CuttingBoard, I::Tomato, I::None, I::TomatoChunks, kCutSeconds, 0,
       "切块"},
      {T::CuttingBoard, I::Wing, I::None, I::ScoredWing, kCutSeconds, 0,
       "改刀"},
      {T::CuttingBoard, I::Rib, I::None, I::RibPieces, kCutSeconds, 0, "剁段"},
      {T::Mixer, I::Egg, I::None, I::BeatenEgg, 1.5f, 0, "打蛋"},
      {T::Mixer, I::Mince, I::Egg, I::MeatMix, 2, 0, "搅匀"},
      {T::Mixer, I::Mince, I::BeatenEgg, I::MeatMix, 2, 0, "搅匀"},
      {T::Stove, I::Tenderized, I::None, I::CookedChop, kCookSeconds,
       kBurnSeconds - kCookSeconds, "煎制"},
      {T::Soup, I::Noodles, I::None, I::Boiled, 6, 5, "煮面"},
      {T::Soup, I::CutGreens, I::None, I::Blanched, 3, 5, "烫菜"},
      {T::Wok, I::TomatoChunks, I::BeatenEgg, I::TomatoEgg, 4.5f, 6, "合炒"},
      {T::Wok, I::Boiled, I::Blanched, I::StirNoodles, 5, 6, "炒面"},
      {T::RiceCooker, I::Rice, I::None, I::RicePortion, 8, 0, "蒸饭", 3},
      {T::Fryer, I::ScoredWing, I::None, I::FriedWing, 5, 4, "炸翅"},
      {T::Fryer, I::RibPieces, I::None, I::FriedRibs, 5, 4, "炸排"},
      {T::Glaze, I::FriedRibs, I::None, I::GlazedRibs, 4, 4, "裹汁"},
      {T::Steamer, I::MeatMix, I::None, I::SteamedEgg, 8, 0, "蒸蛋"},
      {T::Seasoning, I::Boiled, I::None, I::OilNoodles, 2, 0, "泼油"},
      {T::Seasoning, I::FriedWing, I::None, I::SeaweedWing, 1.5f, 0, "拌海苔"},
      {T::Seasoning, I::SteamedEgg, I::None, I::SoyEgg, 1, 0, "淋酱油"},
      {T::Oven, I::Dough, I::None, I::Bread, kBakeSeconds,
       kOvenBurnSeconds - kBakeSeconds, "烘焙"},
      {T::Brewer, I::Tea, I::None, I::MilkTea, kBrewSeconds, 0, "调饮"},
  };
  return kProcesses;
}

const Process* FindProcess(T station, I first, I second) {
  if (first == I::None) {
    return nullptr;
  }
  for (const auto& p : Processes()) {
    if (p.station == station && ((p.first == first && p.second == second) ||
                                 (p.first == second && p.second == first))) {
      return &p;
    }
  }
  return nullptr;
}

I MissingInput(T station, I first) {
  for (const auto& p : Processes()) {
    if (p.station != station || p.second == I::None) {
      continue;
    }
    if (p.first == first) {
      return p.second;
    }
    if (p.second == first) {
      return p.first;
    }
  }
  return I::None;
}

const Process* CurrentProcess(const Station& s) {
  if (!s.item || s.item->kind != ItemKind::Food) {
    return nullptr;
  }
  if (!s.portions) {
    return FindProcess(s.type, s.item->ingredient, s.second);
  }
  for (const auto& p : Processes()) {
    if (p.station == s.type && p.output == s.item->ingredient) {
      return &p;
    }
  }
  return nullptr;
}

bool Station::IsProcessing() const {
  return portions == 0 && CurrentProcess(*this);
}

// 接收快照时也按同一张规则表校验，避免凭空多出份数或错误的双料组合。
bool ValidBatch(const Station& s) {
  const bool idle = s.second == I::None && s.portions == 0 && s.elapsed == 0;
  if (!s.item || s.type == T::Staging || s.type == T::Assembly) {
    return idle;
  }
  if (s.item->kind != ItemKind::Food) {
    return false;
  }
  if (s.item->IsBurnt()) {
    return idle && std::any_of(Processes().begin(), Processes().end(),
                               [&](const Process& p) {
                                 return p.station == s.type && p.grace > 0;
                               });
  }
  const auto* p = CurrentProcess(s);
  if (!p) {
    return idle && MissingInput(s.type, s.item->ingredient) != I::None;
  }
  if (!s.portions) {
    return s.elapsed >= 0 && s.elapsed < p->seconds;
  }
  return s.second == I::None && s.portions > 0 && s.portions <= p->portions &&
         s.elapsed >= p->seconds &&
         (p->grace ? s.elapsed < p->seconds + p->grace
                   : s.elapsed == p->seconds);
}

const std::vector<Recipe>& RecipeBook::All() {
  static const std::vector<Recipe> kRecipes{
      {R::BraisedChop,
       "红烧大排",
       {Item::Food(I::CookedChop)},
       12,
       "大排在切配台拍松，再上炉灶煎熟",
       "大排 → 切配 → 炉灶",
       55},
      {R::OilNoodles,
       "油泼面",
       {Item::Food(I::OilNoodles)},
       8,
       "面坯切面，汤锅煮熟，再到调味台泼油",
       "切面 → 汤锅 → 调味",
       80},
      {R::AlumniCombo,
       "校友套餐",
       {Item::Food(I::CookedChop), Item::Food(I::Blanched),
        Item::Food(I::RicePortion)},
       15,
       "大排煎熟，青菜切好烫熟，配电饭煲米饭",
       "熟大排 + 烫青菜 + 米饭",
       95},
      {R::NanchangNoodles,
       "南昌炒面",
       {Item::Food(I::StirNoodles)},
       10,
       "面和菜分别切好、汤锅煮熟，再合炒",
       "熟面 + 烫青菜 → 炒锅",
       95},
      {R::MilkTea,
       "奶茶",
       {Item::Food(I::MilkTea)},
       6,
       "茶底放入饮料机，取杯直送",
       "茶底 → 饮料机 → 直送",
       55},
      {R::Toast,
       "烤面包",
       {Item::Food(I::Bread)},
       7,
       "整块面坯进烤箱，5 秒后取出",
       "整块面坯 → 烤箱",
       60},
      {R::TeaSet,
       "午茶套餐",
       {Item::Food(I::Bread), Item::Food(I::MilkTea)},
       12,
       "烤面包与一杯奶茶放在同一餐盘",
       "烤面包 + 奶茶",
       85},
      {R::ChopBun,
       "大排面包",
       {Item::Food(I::Bread), Item::Food(I::CookedChop)},
       16,
       "烤面包与拍松煎熟的大排合盘",
       "烤面包 + 熟大排",
       90},
      {R::TomatoEgg,
       "番茄炒蛋",
       {Item::Food(I::TomatoEgg)},
       9,
       "番茄切块，调理台打蛋，两样放进炒锅",
       "番茄块 + 蛋液 → 炒锅",
       75},
      {R::SeaweedWing,
       "海苔鸡翅",
       {Item::Food(I::SeaweedWing)},
       13,
       "鸡翅改刀、油炸，再到调味台拌海苔",
       "改刀 → 油炸 → 调味",
       85},
      {R::SweetRibs,
       "糖醋小排",
       {Item::Food(I::GlazedRibs)},
       14,
       "小排剁段、油炸，再入糖醋锅裹汁",
       "剁段 → 油炸 → 糖醋锅",
       90},
      {R::SoyEgg,
       "肉饼蒸蛋",
       {Item::Food(I::SoyEgg)},
       12,
       "肉糜和蛋在调理台搅匀，蒸熟后淋酱油",
       "肉蛋搅匀 → 蒸笼 → 调味",
       90}};
  return kRecipes;
}

const Recipe& RecipeBook::Get(RecipeId id) {
  for (const Recipe& r : All()) {
    if (r.id == id) {
      return r;
    }
  }
  throw std::invalid_argument("Unknown recipe");
}

bool RecipeBook::Fits(const Item& plate, RecipeId id) {
  if (plate.kind != ItemKind::Plate || plate.IsBurnt()) {
    return false;
  }
  const auto& required = Get(id).required_foods;
  if (plate.foods.size() > required.size()) {
    return false;
  }
  // 每个下标代表配方中的一份。匹配后标记，防止两份同类食材占用同一位置。
  std::vector<bool> used(required.size());
  for (const auto& food : plate.foods) {
    std::size_t i = 0;
    while (i < required.size() &&
           (used[i] || food.ingredient != required[i].ingredient)) {
      ++i;
    }
    if (food.kind != ItemKind::Food || i == required.size()) {
      return false;
    }
    used[i] = true;
  }
  return true;
}

PlateAction PlanPlateAction(const Item& hand, const Station& station,
                            const std::vector<RecipeId>& menu) {
  const bool counter = IsPlatform(station.type);
  if (!station.item || station.IsProcessing()) {
    return PlateAction::Reject;
  }
  const Item& other = *station.item;
  if (hand.kind == other.kind) {
    return counter ? PlateAction::Exchange : PlateAction::Reject;
  }
  const Item& plate = hand.kind == ItemKind::Plate ? hand : other;
  const Item& food = hand.kind == ItemKind::Food ? hand : other;
  if (plate.foods.size() >= kPlateCapacity) {
    return PlateAction::Reject;
  }
  // 只要还能做成今日菜单中的任意一道菜，就可以提前备餐，无需已有对应订单。
  Item candidate = plate;
  candidate.foods.push_back(food);
  if (std::any_of(menu.begin(), menu.end(), [&](RecipeId id) {
        return RecipeBook::Fits(candidate, id);
      })) {
    return PlateAction::Merge;
  }
  // 加工设备只允许盛出可入盘的成品，不能把空盘留在机器里。
  return counter && plate.foods.empty() ? PlateAction::Exchange
                                        : PlateAction::Reject;
}

bool RecipeBook::Matches(const Item& plate, RecipeId id) {
  if (plate.kind == ItemKind::Food) {
    return id == R::MilkTea && plate.ingredient == I::MilkTea;
  }
  return plate.foods.size() == Get(id).required_foods.size() && Fits(plate, id);
}

std::string RecipeBook::PlateDescription(const Item& plate) {
  if (plate.kind != ItemKind::Plate) {
    return "非餐盘";
  }
  if (plate.foods.empty()) {
    return "空餐盘";
  }
  for (const auto& r : All()) {
    if (Matches(plate, r.id)) {
      return r.name;
    }
  }
  for (const auto& r : All()) {
    if (Fits(plate, r.id)) {
      return r.name + " " + std::to_string(plate.foods.size()) + "/" +
             std::to_string(r.required_foods.size());
    }
  }
  return plate.IsBurnt() ? "焦菜（不可交付）" : "未完成菜品";
}

}  // namespace kitchen
