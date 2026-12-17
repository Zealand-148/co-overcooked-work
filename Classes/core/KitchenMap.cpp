#include "KitchenMap.h"

#include <stdexcept>

namespace kitchen {

namespace {

Station MakeStation(int id, StationType type, float x, float y) {
    Station station;
    station.id = id;
    station.type = type;
    station.center = {x, y};
    return station;
}

Rect MakeWall(float x, float y, float width, float height) {
    return {{x, y}, {width / 2.0F, height / 2.0F}};
}

void AddSharedSources(std::vector<Station>* stations) {
    stations->push_back(MakeStation(1, StationType::TomatoSource, 110, 510));
    stations->push_back(MakeStation(2, StationType::OnionSource, 270, 510));
    stations->push_back(MakeStation(3, StationType::ChickenSource, 110, 65));
    stations->push_back(MakeStation(4, StationType::PlateSource, 270, 65));
    stations->push_back(MakeStation(7, StationType::Trash, 1030, 65));
}

}  // namespace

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
        return heat == HeatState::Burnt;
    }
    return std::any_of(foods.begin(), foods.end(), [](const Item& food) {
        return food.IsBurnt();
    });
}

KitchenLevel BuildLevel(LevelId id) {
    KitchenLevel level;
    level.id = id;
    AddSharedSources(&level.stations);
    if (id == LevelId::SunnyKitchen) {
        // Open kitchen: simple U-shaped counter, three recipes in a fixed cycle.
        level.name = "阳光小厨";
        level.target_score = 400;
        level.order_sequence = {RecipeId::TomatoSoup, RecipeId::FriedChicken,
                                RecipeId::GardenVegetables, RecipeId::TomatoSoup};
        level.stations.push_back(MakeStation(5, StationType::CuttingBoard, 560, 510));
        level.stations.push_back(MakeStation(6, StationType::Stove, 780, 510));
        level.stations.push_back(MakeStation(8, StationType::Assembly, 560, 65));
        level.stations.push_back(MakeStation(9, StationType::Serving, 800, 65));
        level.stations.push_back(MakeStation(10, StationType::Assembly, 990, 280));
        level.walls = {MakeWall(560, 290, 260, 76)};
        level.spawn_points = {{390, 420}, {390, 160}};
    } else if (id == LevelId::IslandKitchen) {
        // Split kitchen: central island divides movement; order cycle differs.
        level.name = "环岛餐厅";
        level.target_score = 500;
        level.duration_seconds = 210.0F;
        level.order_seconds = 65.0F;
        level.max_orders = 4;
        level.order_sequence = {RecipeId::GardenVegetables, RecipeId::FriedChicken,
                                RecipeId::TomatoSoup, RecipeId::GardenVegetables};
        level.stations.push_back(MakeStation(5, StationType::CuttingBoard, 515, 510));
        level.stations.push_back(MakeStation(11, StationType::CuttingBoard, 695, 65));
        level.stations.push_back(MakeStation(6, StationType::Stove, 795, 510));
        level.stations.push_back(MakeStation(8, StationType::Assembly, 485, 65));
        level.stations.push_back(MakeStation(9, StationType::Serving, 985, 430));
        level.stations.push_back(MakeStation(10, StationType::Assembly, 985, 180));
        level.walls = {MakeWall(530, 275, 100, 240),
                       MakeWall(730, 310, 100, 190)};
        level.spawn_points = {{155, 300}, {310, 300}};
    } else {
        throw std::invalid_argument("Unknown kitchen level");
    }
    return level;
}

std::string IngredientName(const Ingredient& ingredient) {
    switch (ingredient) {
        case Ingredient::Tomato: return "番茄";
        case Ingredient::Onion: return "洋葱";
        case Ingredient::Chicken: return "鸡肉";
    }
    return "未知食材";
}

std::string StationName(StationType type) {
    switch (type) {
        case StationType::TomatoSource: return "番茄箱";
        case StationType::OnionSource: return "洋葱箱";
        case StationType::ChickenSource: return "鸡肉箱";
        case StationType::PlateSource: return "餐盘架";
        case StationType::CuttingBoard: return "切配台";
        case StationType::Stove: return "炉灶";
        case StationType::Assembly: return "装盘台";
        case StationType::Serving: return "出餐口";
        case StationType::Trash: return "回收桶";
    }
    return "工位";
}

std::string HeatName(const HeatState& heat) {
    switch (heat) {
        case HeatState::Raw: return "生";
        case HeatState::Cooked: return "熟";
        case HeatState::Burnt: return "焦";
    }
    return "未知";
}

}  // namespace kitchen
