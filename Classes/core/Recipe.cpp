#include "Recipe.h"

#include <map>
#include "KitchenMap.h"

namespace kitchen {

namespace {

// Chopped/marinated at a prep station, then heated at a hot station.
Item Prepared(Ingredient ingredient) {
    Item food = Item::Food(ingredient);
    food.chopped = true;
    food.heat = HeatState::Cooked;
    return food;
}

// Chopped at the cutting board but never heated (cold dishes, scallion oil).
Item Chopped(Ingredient ingredient) {
    Item food = Item::Food(ingredient);
    food.chopped = true;
    food.heat = HeatState::Raw;
    return food;
}

// Steamed, boiled or ground straight from the crate without a prep step
// (rice, qingtuan dough, sakura cake batter, soy milk).
Item Steamed(Ingredient ingredient) {
    Item food = Item::Food(ingredient);
    food.chopped = false;
    food.heat = HeatState::Cooked;
    return food;
}

}  // namespace

const Recipe& RecipeBook::Get(RecipeId id) {
    // ---- v1 轻量版：学苑 / 西苑 / 夜宵档 ----
    static const Recipe tomato_soup{
        RecipeId::TomatoSoup, "学苑番茄汤", {Prepared(Ingredient::Tomato)}, 100,
        "番茄：切配 → 炉灶加热 → 装盘 → 出餐", "番茄 · 切配 + 加热"};
    static const Recipe fried_chicken{
        RecipeId::FriedChicken, "同济鸡排", {Prepared(Ingredient::Chicken)}, 140,
        "鸡肉：切配 → 加热（炉灶或煎炸锅）→ 装盘", "鸡肉 · 切配 + 加热"};
    static const Recipe vegetables{
        RecipeId::GardenVegetables, "同济双蔬",
        {Prepared(Ingredient::Tomato), Prepared(Ingredient::Onion)}, 200,
        "番茄 + 洋葱：分别切配、加热 → 同一餐盘", "番茄 + 洋葱 · 各切配 + 加热"};
    static const Recipe salad{
        RecipeId::Salad, "学苑沙拉",
        {Chopped(Ingredient::Tomato), Chopped(Ingredient::Onion)}, 80,
        "番茄 + 洋葱：切配（不加热）→ 同一餐盘", "番茄 + 洋葱 · 切配（不加热）"};
    static const Recipe platter{
        RecipeId::Platter, "同济三拼",
        {Prepared(Ingredient::Tomato), Prepared(Ingredient::Onion),
         Prepared(Ingredient::Chicken)},
        300, "番茄 + 洋葱 + 鸡肉：各自切配、加热 → 同一餐盘",
        "番茄 + 洋葱 + 鸡肉 · 各切配 + 加热"};

    // ---- v2 招牌菜版：西苑 / 嘉定校区 ----
    static const Recipe pork_chop{
        RecipeId::PorkChop, "同济大排", {Prepared(Ingredient::PorkChop)}, 180,
        "猪排：腌制台腌制 → 煎炸锅煎炸 → 装盘", "猪排 · 腌制 + 煎炸", 60.0F};
    static const Recipe braised_pork{
        RecipeId::BraisedPork, "同济红烧肉", {Prepared(Ingredient::PorkBelly)}, 240,
        "五花肉：切配 → 炖锅慢炖（或炉灶）→ 装盘", "五花肉 · 切配 + 炖煮", 70.0F};
    static const Recipe pork_rice{
        RecipeId::PorkRice, "同济大排饭",
        {Prepared(Ingredient::PorkChop), Steamed(Ingredient::Rice)}, 260,
        "大排（腌制 + 煎炸）+ 米饭（米饭箱 → 蒸笼）→ 同一餐盘",
        "猪排 + 米饭 · 腌煎 + 蒸", 75.0F};
    static const Recipe chicken_rice{
        RecipeId::ChickenRice, "同济鸡排饭",
        {Prepared(Ingredient::Chicken), Steamed(Ingredient::Rice)}, 200,
        "鸡排（切配 + 加热）+ 米饭（米饭箱 → 蒸笼）→ 同一餐盘",
        "鸡肉 + 米饭 · 切配 + 蒸", 65.0F};

    // ---- v3 完整校园版：嘉定 / 夜宵档 / 樱花食堂 ----
    static const Recipe xiaolongbao{
        RecipeId::Xiaolongbao, "同济小笼包",
        {Prepared(Ingredient::Flour), Prepared(Ingredient::MeatFilling)}, 220,
        "面粉 + 肉馅：切配台包制 → 蒸笼蒸熟 → 同一餐盘",
        "面粉 + 肉馅 · 包制 + 蒸", 65.0F};
    static const Recipe scallion_noodles{
        RecipeId::ScallionNoodles, "葱油拌面",
        {Steamed(Ingredient::Noodles), Chopped(Ingredient::Scallion)}, 150,
        "面条：煮面炉煮制；葱：切配成葱油；合并装盘",
        "面条 + 葱 · 煮 + 切配", 50.0F};
    static const Recipe soy_milk_youtiao{
        RecipeId::SoyMilkYoutiao, "豆浆油条",
        {Steamed(Ingredient::Soybean), Prepared(Ingredient::Flour)}, 120,
        "黄豆：豆浆机磨浆；面粉：切配台和面 → 煎炸锅炸油条；合并装盘",
        "黄豆 + 面粉 · 磨浆 + 炸", 55.0F};
    static const Recipe qingtuan{
        RecipeId::Qingtuan, "同济青团",
        {Steamed(Ingredient::GlutinousFlour), Steamed(Ingredient::RedBean)}, 160,
        "糯米粉 + 豆沙：分别上蒸笼蒸熟 → 同一餐盘（樱花季限定）",
        "糯米粉 + 豆沙 · 蒸（春季限定）", 50.0F};
    static const Recipe sakura_cake{
        RecipeId::SakuraCake, "樱花糕",
        {Steamed(Ingredient::RiceFlour), Steamed(Ingredient::Sakura)}, 180,
        "米粉 + 樱花：分别上蒸笼蒸熟 → 同一餐盘（樱花季限定）",
        "米粉 + 樱花 · 蒸（春季限定）", 55.0F};

    switch (id) {
        case RecipeId::TomatoSoup: return tomato_soup;
        case RecipeId::FriedChicken: return fried_chicken;
        case RecipeId::GardenVegetables: return vegetables;
        case RecipeId::Salad: return salad;
        case RecipeId::Platter: return platter;
        case RecipeId::PorkChop: return pork_chop;
        case RecipeId::BraisedPork: return braised_pork;
        case RecipeId::PorkRice: return pork_rice;
        case RecipeId::ChickenRice: return chicken_rice;
        case RecipeId::Xiaolongbao: return xiaolongbao;
        case RecipeId::ScallionNoodles: return scallion_noodles;
        case RecipeId::SoyMilkYoutiao: return soy_milk_youtiao;
        case RecipeId::Qingtuan: return qingtuan;
        case RecipeId::SakuraCake: return sakura_cake;
    }
    return tomato_soup;
}

std::vector<Recipe> RecipeBook::All() {
    return {Get(RecipeId::TomatoSoup), Get(RecipeId::FriedChicken),
            Get(RecipeId::GardenVegetables), Get(RecipeId::Salad),
            Get(RecipeId::Platter), Get(RecipeId::PorkChop),
            Get(RecipeId::BraisedPork), Get(RecipeId::PorkRice),
            Get(RecipeId::ChickenRice), Get(RecipeId::Xiaolongbao),
            Get(RecipeId::ScallionNoodles), Get(RecipeId::SoyMilkYoutiao),
            Get(RecipeId::Qingtuan), Get(RecipeId::SakuraCake)};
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
