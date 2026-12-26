#pragma once

#include "GameTypes.h"

namespace kitchen {

// 一条配方同时描述判定条件、分值和展示文案，订单只需保存 RecipeId。
struct Recipe {
    RecipeId id;
    std::string name;
    std::vector<Item> required_foods;
    int points;
    std::string instructions;
    // 订单卡使用简短的食材和工序说明。
    std::string brief;
};

// 无需持有对局状态。不同房间可共享只读菜谱，菜单与判分也使用同一份数据。
class RecipeBook {
public:
    static const Recipe& Get(RecipeId id);
    static const std::vector<Recipe>& All();
    // 内容必须完全一致，允许调整装盘顺序，但不允许重复使用同一份食材。
    static bool Matches(const Item& plate, RecipeId id);
    static std::string PlateDescription(const Item& plate);
};

}  // namespace kitchen
