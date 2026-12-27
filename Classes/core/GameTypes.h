#ifndef STOVE_SQUAD_CLASSES_CORE_GAME_TYPES_H_
#define STOVE_SQUAD_CLASSES_CORE_GAME_TYPES_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kitchen {

// 规则层用世界坐标和秒描述运动，不依赖 Cocos 屏幕尺寸。
// v7 沿用中岛布局，加入通用平台和按菜单分配的设备。与环形测试版 v6 的快照不兼容。
constexpr int kProtocolVersion = 7;
constexpr uint16_t kDefaultPort = 47077;
constexpr float kFixedStep = 1.0F / 30.0F;
constexpr float kPlayerRadius = 18.0F;
constexpr float kPlayerSpeed = 225.0F;
constexpr float kSprintMultiplier = 1.65F;
constexpr float kStaminaSeconds = 2.4F;
// 玩家中心到矩形工位边缘的最大交互距离，包含玩家半径。
constexpr float kInteractRange = 42.0F;
constexpr float kCutSeconds = 2.5F;
constexpr float kCookSeconds = 4.0F;
constexpr float kBrewSeconds = 3.0F;
constexpr float kBakeSeconds = 5.0F;
constexpr float kOvenBurnSeconds = 10.0F;
constexpr float kBurnSeconds = 8.0F;  // 自下锅起累计，含前 4 秒加热。
constexpr int kMissionBonus = 5;      // 同一局全队共用一次校园任务奖励。
constexpr std::size_t kPlateCapacity = 4;
constexpr std::size_t kEventHistoryLimit = 40;
// 席位保留时间由房间维护，独立于可暂停的关卡计时。
constexpr float kReconnectRetentionSeconds = 60.0F;

// 轻量值类型。运算符返回新向量，计算候选位置时不会先修改玩家。
struct Vec2 {
  float x{0.0F};
  float y{0.0F};

  Vec2 operator+(const Vec2& rhs) const { return {x + rhs.x, y + rhs.y}; }
  Vec2 operator*(float scale) const { return {x * scale, y * scale}; }
};

inline float DistanceSquared(const Vec2& a, const Vec2& b) {
  const float dx = a.x - b.x;
  const float dy = a.y - b.y;
  return dx * dx + dy * dy;
}

// 保留摇杆的小幅输入，但把过大的方向压到单位圆内，防止斜向移动加速。
inline Vec2 ClampDirection(float x, float y) {
  if (!std::isfinite(x) || !std::isfinite(y)) {
    return {};
  }
  const float length_squared = x * x + y * y;
  if (length_squared <= 1.0F) {
    return {x, y};
  }
  const float inverse_length = 1.0F / std::sqrt(length_squared);
  return {x * inverse_length, y * inverse_length};
}

// 部分枚举的底层数值也用于网络协议。添加成员时要同步检查协议范围，避免重排旧值。
enum class LevelId { SunnyKitchen = 1, IslandKitchen = 2 };
enum class Phase { Lobby, Playing, Paused, Finished };
enum class StationType {
  PorkChopSource,
  GreensSource,
  DoughSource,
  PlateSource,
  CuttingBoard,
  Stove,
  Assembly,
  Serving,
  Trash,
  Staging,
  Customer,
  TeaSource,
  Brewer,
  Oven,
  TomatoSource,
  EggSource,
  RiceSource,
  WingSource,
  RibSource,
  MinceSource,
  Mixer,
  Soup,
  Wok,
  RiceCooker,
  Fryer,
  Glaze,
  Steamer,
  Seasoning,
};
// 木色备料台和绿色加号台保留各自的外观，共用取放与合盘规则。
inline bool IsPlatform(StationType type) {
  return type == StationType::Staging || type == StationType::Assembly;
}

// 与厨师图集的列顺序一致。位移归零时保留上一次的朝向。
enum class Facing { Down, Right, Up, Left };
// 每个枚举是一个可拿起的物品形态，避免三组独立标志产生“生的熟面”等无效组合。
enum class Ingredient {
  PorkChop,
  Greens,
  Dough,
  Tea,
  Tomato,
  Egg,
  Rice,
  Wing,
  Rib,
  Mince,
  Tenderized,
  CutGreens,
  Noodles,
  TomatoChunks,
  ScoredWing,
  RibPieces,
  BeatenEgg,
  MeatMix,
  Boiled,
  Blanched,
  FriedWing,
  FriedRibs,
  SteamedEgg,
  CookedChop,
  OilNoodles,
  TomatoEgg,
  StirNoodles,
  RicePortion,
  SeaweedWing,
  GlazedRibs,
  SoyEgg,
  MilkTea,
  Bread,
  Burnt,
  None
};
enum class ItemKind { Food, Plate };
enum class RecipeId {
  BraisedChop,
  OilNoodles,
  AlumniCombo,
  NanchangNoodles,
  MilkTea,
  Toast,
  TeaSet,
  ChopBun,
  TomatoEgg,
  SeaweedWing,
  SweetRibs,
  SoyEgg
};
enum class RejectCode {
  None,
  BadMessage,
  WrongPhase,
  InvalidPlayer,
  DuplicateRequest,
  InvalidStation,
  OutOfRange,
  HandsFull,
  HandsEmpty,
  StationOccupied,
  StationEmpty,
  NeedsFood,
  NeedsPlate,
  NotReady,
  WrongRecipe,
  OrderUnavailable,
  InvalidDirection,
};

// 单个物品的两种形态。食材携带工序状态，餐盘按值拥有食材，不依赖工位的寿命。
// Food 和 Plate 工厂集中初始化，规则层只允许把 Food 加入 Plate。
struct Item {
  ItemKind kind{ItemKind::Food};
  Ingredient ingredient{Ingredient::PorkChop};
  std::vector<Item> foods;

  static Item Food(Ingredient ingredient);
  static Item Plate();
  bool IsBurnt() const;
};

// 每个玩家只有一个可选槽位，端起一盘校友套餐仍然只占一只手。
struct Player {
  int id{0};
  std::string name;
  Vec2 position;
  Vec2 direction;
  Facing facing{Facing::Down};
  float stamina{kStaminaSeconds};
  bool sprint_requested{false};
  bool exhausted{false};
  std::optional<Item> held_item;
  bool connected{true};
  bool ready{false};
};

// 工位占用情况和加工进度属于工位。玩家离开后它仍继续加工，搭档也可以来取。
struct Station {
  int id{0};
  StationType type{StationType::Assembly};
  Vec2 center;
  Vec2 half_size{45.0F, 36.0F};
  std::optional<Item> item;
  Ingredient second{Ingredient::None};  // 双料锅开工后，第二份原料保留到完成。
  int portions{0};  // 0 表示空台、待投料或加工中；有成品后每次取一份。
  float elapsed{0.0F};

  // 界面提示和取走判定共用该查询，避免两边重复判断火候。
  bool IsProcessing() const;
};

struct Rect {
  Vec2 center;
  Vec2 half_size;
};

// 订单号唯一标识一次需求。相同菜谱的两张订单可以有不同的剩余时间。
struct Order {
  uint64_t id{0};
  RecipeId recipe{RecipeId::BraisedChop};
  float remaining_seconds{0.0F};
  float initial_seconds{0.0F};
};

// 关卡蓝图。GameSession::Reset 复制初始工位，运行时修改不污染下一局。
struct KitchenLevel {
  LevelId id{LevelId::SunnyKitchen};
  std::string name;
  Vec2 world_size{1120.0F, 580.0F};
  float duration_seconds{180.0F};
  int target_revenue{40};
  int max_orders{3};
  // 关卡只定义任务内容，是否已获奖励是每一局各自的状态。
  RecipeId mission_recipe{RecipeId::AlumniCombo};
  std::string mission_name;
  std::string mission_note;  // 开局留言和选关预览共用，不参与收款。
  std::vector<RecipeId> order_sequence;
  // 同一位顾客从队首走到订单栏时保持序号和菜品一致。
  RecipeId Request(uint64_t customer) const {
    return order_sequence.at((customer - 1) % order_sequence.size());
  }
  std::vector<Station> stations;
  std::vector<Rect> walls;
  std::vector<Vec2> spawn_points;
};

}  // namespace kitchen

#endif  // STOVE_SQUAD_CLASSES_CORE_GAME_TYPES_H_
