#include "Recipe.h"

#include <map>
#include "KitchenMap.h"

#include <sstream>

namespace kitchen {

namespace {

Item Prepared(Ingredient ingredient) {
    Item food = Item::Food(ingredient);
    food.chopped = true;
    food.heat = HeatState::Cooked;
    return food;
}

}  // namespace

const Recipe& RecipeBook::Get(RecipeId id) {
    static const Recipe tomato_soup{
        RecipeId::TomatoSoup, "暖心番茄汤", {Prepared(Ingredient::Tomato)}, 100,
        "番茄：切配 → 加热；放入餐盘交付", "番茄 · 切配 + 加热"};
    static const Recipe fried_chicken{
        RecipeId::FriedChicken, "香煎鸡排", {Prepared(Ingredient::Chicken)}, 140,
        "鸡肉：切配 → 加热；放入餐盘交付", "鸡肉 · 切配 + 加热"};
    static const Recipe vegetables{
        RecipeId::GardenVegetables, "田园双蔬",
        {Prepared(Ingredient::Tomato), Prepared(Ingredient::Onion)}, 200,
        "番茄 + 洋葱：分别切配、加热；在同一餐盘合并", "番茄 + 洋葱 · 各切配 + 加热"};
    switch (id) {
        case RecipeId::TomatoSoup: return tomato_soup;
        case RecipeId::FriedChicken: return fried_chicken;
        case RecipeId::GardenVegetables: return vegetables;
    }
    return tomato_soup;
}

std::vector<Recipe> RecipeBook::All() {
    return {Get(RecipeId::TomatoSoup), Get(RecipeId::FriedChicken),
            Get(RecipeId::GardenVegetables)};
}

bool RecipeBook::Matches(const Item& plate, RecipeId id) {
    if (plate.kind != ItemKind::Plate || plate.IsBurnt()) {
        return false;
    }
    const Recipe& recipe = Get(id);
    if (plate.foods.size() != recipe.required_foods.size()) {
        return false;
    }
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
    std::vector<std::string> parts;
    for (const Recipe& recipe : All()) {
        if (Matches(plate, recipe.id)) {
            return recipe.name;
        }
    }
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
