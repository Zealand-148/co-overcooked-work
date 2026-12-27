#ifndef STOVE_SQUAD_CLASSES_CORE_KITCHEN_MAP_H_
#define STOVE_SQUAD_CLASSES_CORE_KITCHEN_MAP_H_

#include <string>
#include <vector>

#include "core/GameTypes.h"

namespace kitchen {

// 校区的完整候选菜单。BuildLevel(id) 使用完整菜单，保持存档、测试和旧调用兼容。
std::vector<RecipeId> CampusMenu(LevelId id);

// 接受 1–4 道自选菜或完整校区菜单。菜品必须属于该校区，且不能重复。
bool ValidDailyMenu(LevelId id, const std::vector<RecipeId>& menu);

// 仅供所选菜品使用的原料箱、加工设备与装盘工位。结构工位不在结果中。
std::vector<StationType> RequiredStationTypes(
    const std::vector<RecipeId>& menu);

// 按标识构造关卡初始数据。非法标识抛出 std::invalid_argument，不会静默切换地图。
KitchenLevel BuildLevel(LevelId id);

// 当日未使用的原料箱、加工设备和装盘工位会变成普通备料台，位置与碰撞范围不变。
KitchenLevel BuildLevel(LevelId id, const std::vector<RecipeId>& menu);

// 玩家中心能否站在该位置。实际移动使用默认碰撞半径，寻路可额外预留转角空间。
bool IsWalkable(const KitchenLevel& level, const Vec2& position,
                float clearance = 0.0F);

// 共享的只读查询。返回 nullptr 或传入容器内的工位地址，不可跨快照保存。
const Station* NearestStation(const Player& player,
                              const std::vector<Station>& stations);

// 点击工位时查询一次，按行走顺序返回世界坐标折点和终点，不含起点。
// 已在目标范围内或没有可行路线时返回空列表，可用 NearestStation 区分。
std::vector<Vec2> RouteToStation(const KitchenLevel& level,
                                 const Player& player, int station_id);

// 展示名与枚举分离，修改中文文案不会改变线协议中的数值。
std::string IngredientName(const Ingredient& ingredient);
std::string StationName(StationType type);

}  // namespace kitchen

#endif  // STOVE_SQUAD_CLASSES_CORE_KITCHEN_MAP_H_
