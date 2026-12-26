#include "Recipe.h"

#include <map>
#include <stdexcept>

#include "KitchenMap.h"

namespace kitchen {

namespace {

// 用完成态食材描述要求。订单校验只需比较数据，无需为每一道菜另写一段流程。
Item Prepared(Ingredient ingredient) {
    Item food = Item::Food(ingredient);
    food.chopped = true;
    food.heat = HeatState::Cooked;
    return food;
}

}  // namespace

const std::vector<Recipe>& RecipeBook::All() {
    // 局部静态对象只初始化一次。刷新手持物时无需重复复制字符串和食材列表。
    static const std::vector<Recipe> recipes{
        {RecipeId::BraisedChop, "红烧大排", {Prepared(Ingredient::PorkChop)}, 100,
         "大排切配后加热，装盘交付", "大排 · 切配再加热"},
        {RecipeId::OilNoodles, "油泼面", {Prepared(Ingredient::Dough)}, 140,
         "面坯切成面条后加热，装盘交付", "面坯 · 切面再加热"},
        {RecipeId::AlumniCombo, "校友套餐",
         {Prepared(Ingredient::PorkChop), Prepared(Ingredient::Greens)}, 200,
         "大排和青菜分别切配、加热，合进同一餐盘", "大排 + 青菜 · 各切配加热"},
        {RecipeId::NanchangNoodles, "南昌炒面",
         {Prepared(Ingredient::Dough), Prepared(Ingredient::Greens)}, 180,
         "面坯切面、青菜切配，分别加热后合进同一餐盘", "面坯 + 青菜 · 各切配加热"},
    };
    return recipes;
}

const Recipe& RecipeBook::Get(RecipeId id) {
    for (const Recipe& recipe : All()) {
        if (recipe.id == id) return recipe;
    }
    // 错误的菜谱编号意味着配置或调用有误，不能把它当成第一道菜进行计分。
    throw std::invalid_argument("Unknown recipe");
}

bool RecipeBook::Matches(const Item& plate, RecipeId id) {
    if (plate.kind != ItemKind::Plate || plate.IsBurnt()) {
        return false;
    }
    const Recipe& recipe = Get(id);
    if (plate.foods.size() != recipe.required_foods.size()) {
        return false;
    }
    // 先比较总量，再一一配对。used 将顺序无关的匹配限制为“一份实物只能用一次”。
    std::vector<bool> used(plate.foods.size(), false);
    for (const Item& expected : recipe.required_foods) {
        bool found = false;
        for (size_t i = 0; i < plate.foods.size(); ++i) {
            const Item& actual = plate.foods[i];
            if (!used[i] && actual.kind == ItemKind::Food &&
                actual.ingredient == expected.ingredient &&
                actual.chopped == expected.chopped && actual.heat == expected.heat) {
                used[i] = true;
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

std::string RecipeBook::PlateDescription(const Item& plate) {
    if (plate.kind != ItemKind::Plate) {
        return "非餐盘";
    }
    if (plate.foods.empty()) {
        return "空餐盘";
    }
    for (const Recipe& recipe : All()) {
        if (Matches(plate, recipe.id)) {
            return recipe.name;
        }
    }
    // 尚未命中配方时按食材汇总，map 的有序遍历让装盘先后不影响提示顺序。
    std::map<Ingredient, int> counts;
    for (const Item& food : plate.foods) {
        ++counts[food.ingredient];
    }
    bool first = true;
    std::string result = plate.IsBurnt() ? "焦菜（不可交付）" : "未完成菜品";
    for (const auto& [ingredient, count] : counts) {
        result += (first ? "：" : "、");
        result += IngredientName(ingredient) + "×" + std::to_string(count);
        first = false;
    }
    return result;
}

}  // namespace kitchen
