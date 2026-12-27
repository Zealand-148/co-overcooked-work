#pragma once

#include "GameTypes.h"

namespace kitchen {

// 一条配方同时描述判定条件、售价（元）和展示文案，订单只需保存 RecipeId。
struct Recipe {
    RecipeId id;
    std::string name;
    std::vector<Item> required_foods;
    int price;
    std::string instructions;
    // 订单卡使用简短的食材和工序说明。
    std::string brief;
    float seconds;
};

struct Process {
    StationType station;
    Ingredient first;
    Ingredient second;
    Ingredient output;
    float seconds;
    float grace; // 成熟后仍能安全等待的秒数。0 为自动停机保温。
    const char* verb;
    int portions{1};
};

const std::vector<Process>& Processes();
const Process* FindProcess(StationType station, Ingredient first, Ingredient second = Ingredient::None);
const Process* CurrentProcess(const Station& station);
Ingredient MissingInput(StationType station, Ingredient first);
Ingredient Supply(StationType station);
bool ValidBatch(const Station& station);

// 两个槽位都有物品时，交互按钮和房主使用同一套判定。
enum class PlateAction { Merge, Exchange, Reject };
PlateAction PlanPlateAction(const Item& hand, const Station& station,
                            const std::vector<RecipeId>& menu);

// 无需持有对局状态。不同房间可共享只读菜谱，菜单与收款也使用同一份数据。
class RecipeBook {
public:
    static const Recipe& Get(RecipeId id);
    static const std::vector<Recipe>& All();
    // 内容必须完全一致，允许调整装盘顺序，但不允许重复使用同一份食材。
    static bool Fits(const Item& plate, RecipeId id);  // 也接受配方部件的子集。
    static bool Matches(const Item& plate, RecipeId id);
    static std::string PlateDescription(const Item& plate);
};

}  // namespace kitchen
