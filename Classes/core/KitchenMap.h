#pragma once

#include "GameTypes.h"

namespace kitchen {

// 按标识构造关卡初始数据。非法标识抛出 std::invalid_argument，不会静默切换地图。
KitchenLevel BuildLevel(LevelId id);

// 玩家中心能否站在该位置。实际移动使用默认碰撞半径，寻路可额外预留转角空间。
bool IsWalkable(const KitchenLevel& level, const Vec2& position, float clearance = 0.0F);

// 共享的只读查询。返回 nullptr 或传入容器内的工位地址，不可跨快照保存。
const Station* NearestStation(const Player& player, const std::vector<Station>& stations);

// 点击工位时查询一次，按行走顺序返回世界坐标折点和终点，不含起点。
// 已在目标范围内或没有可行路线时返回空列表，可用 NearestStation 区分。
std::vector<Vec2> RouteToStation(const KitchenLevel& level, const Player& player, int station_id);

// 展示名与枚举分离，修改中文文案不会改变线协议中的数值。
std::string IngredientName(const Ingredient& ingredient);
std::string StationName(StationType type);
std::string HeatName(const HeatState& heat);

}  // namespace kitchen
