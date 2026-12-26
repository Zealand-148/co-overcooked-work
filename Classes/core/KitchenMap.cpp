#include "KitchenMap.h"

#include <cmath>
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
    // Each level only stocks the crates and processors its menu needs, so the
    // kitchen layout itself teaches the recipes of that canteen.
    if (id == LevelId::SunnyKitchen) {
        // 学苑食堂 (v1): open kitchen, U-shaped counter, 3 orders at a time.
        level.name = "学苑食堂";
        level.target_score = 400;
        level.order_seconds = 55.0F;
        level.max_orders = 3;
        level.order_sequence = {RecipeId::TomatoSoup, RecipeId::FriedChicken,
                                RecipeId::GardenVegetables, RecipeId::Salad,
                                RecipeId::Platter};
        level.stations = {
            MakeStation(1, StationType::TomatoSource, 110, 510),
            MakeStation(2, StationType::OnionSource, 270, 510),
            MakeStation(3, StationType::ChickenSource, 110, 65),
            MakeStation(4, StationType::PlateSource, 270, 65),
            MakeStation(5, StationType::CuttingBoard, 560, 510),
            MakeStation(6, StationType::Stove, 780, 510),
            MakeStation(7, StationType::Trash, 1030, 65),
            MakeStation(8, StationType::Assembly, 560, 65),
            MakeStation(9, StationType::Serving, 800, 65),
            MakeStation(10, StationType::Assembly, 990, 280),
        };
        level.walls = {MakeWall(560, 290, 260, 76)};
        level.spawn_points = {{390, 420}, {390, 160}};
    } else if (id == LevelId::IslandKitchen) {
        // 西苑食堂 (v1 + v2 signature dishes): two islands, two cutting boards,
        // stove + fryer + braiser + marinade bar for 大排 and 红烧肉.
        level.name = "西苑食堂";
        level.target_score = 500;
        level.duration_seconds = 210.0F;
        level.order_seconds = 65.0F;
        level.max_orders = 4;
        level.order_sequence = {RecipeId::FriedChicken, RecipeId::GardenVegetables,
                                RecipeId::PorkChop, RecipeId::BraisedPork,
                                RecipeId::Platter};
        level.stations = {
            MakeStation(1, StationType::TomatoSource, 100, 510),
            MakeStation(2, StationType::OnionSource, 190, 510),
            MakeStation(3, StationType::PorkChopSource, 280, 510),
            MakeStation(4, StationType::PorkBellySource, 370, 510),
            MakeStation(5, StationType::CuttingBoard, 515, 510),
            MakeStation(6, StationType::Stove, 640, 510),
            MakeStation(7, StationType::Fryer, 770, 510),
            MakeStation(8, StationType::Braiser, 900, 510),
            MakeStation(9, StationType::ChickenSource, 100, 65),
            MakeStation(10, StationType::PlateSource, 190, 65),
            MakeStation(11, StationType::CuttingBoard, 430, 65),
            MakeStation(12, StationType::Marinate, 560, 65),
            MakeStation(13, StationType::Assembly, 700, 65),
            MakeStation(14, StationType::Trash, 1030, 65),
            MakeStation(15, StationType::Assembly, 985, 180),
            MakeStation(16, StationType::Serving, 985, 430),
        };
        level.walls = {MakeWall(530, 275, 100, 240),
                       MakeWall(730, 310, 100, 190)};
        level.spawn_points = {{155, 300}, {310, 300}};
    } else if (id == LevelId::NightMarket) {
        // 同济夜宵档 (v1): double stoves, narrow corridor, one serving window,
        // 35 s orders with two cutting boards, a noodle pot and a steamer.
        level.name = "同济夜宵档";
        level.target_score = 650;
        level.order_seconds = 35.0F;
        level.max_orders = 4;
        level.order_sequence = {RecipeId::ScallionNoodles, RecipeId::Xiaolongbao,
                                RecipeId::Salad, RecipeId::Platter};
        level.stations = {
            MakeStation(1, StationType::TomatoSource, 70, 510),
            MakeStation(2, StationType::OnionSource, 155, 510),
            MakeStation(3, StationType::ChickenSource, 240, 510),
            MakeStation(4, StationType::NoodleSource, 325, 510),
            MakeStation(5, StationType::ScallionSource, 410, 510),
            MakeStation(6, StationType::CuttingBoard, 500, 510),
            MakeStation(7, StationType::CuttingBoard, 590, 510),
            MakeStation(8, StationType::NoodlePot, 680, 510),
            MakeStation(9, StationType::Steamer, 770, 510),
            MakeStation(10, StationType::Stove, 860, 510),
            MakeStation(11, StationType::Stove, 950, 510),
            MakeStation(12, StationType::FlourSource, 70, 65),
            MakeStation(13, StationType::MeatFillingSource, 155, 65),
            MakeStation(14, StationType::PlateSource, 240, 65),
            MakeStation(15, StationType::Assembly, 380, 65),
            MakeStation(16, StationType::Assembly, 560, 65),
            MakeStation(17, StationType::Serving, 820, 65),
            MakeStation(18, StationType::Trash, 1030, 65),
        };
        level.walls = {MakeWall(560, 290, 440, 160)};
        level.spawn_points = {{390, 420}, {390, 160}};
    } else if (id == LevelId::JiadingCanteen) {
        // 嘉定校区食堂 (v2): single island, steamer + fryer + soy milk machine,
        // central serving window.
        level.name = "嘉定校区食堂";
        level.target_score = 550;
        level.duration_seconds = 210.0F;
        level.order_seconds = 60.0F;
        level.max_orders = 3;
        level.order_sequence = {RecipeId::Xiaolongbao, RecipeId::SoyMilkYoutiao,
                                RecipeId::PorkRice, RecipeId::ChickenRice};
        level.stations = {
            MakeStation(1, StationType::FlourSource, 90, 510),
            MakeStation(2, StationType::MeatFillingSource, 180, 510),
            MakeStation(3, StationType::SoybeanSource, 270, 510),
            MakeStation(4, StationType::ChickenSource, 360, 510),
            MakeStation(5, StationType::RiceSource, 450, 510),
            MakeStation(6, StationType::PlateSource, 560, 510),
            MakeStation(7, StationType::CuttingBoard, 670, 510),
            MakeStation(8, StationType::Steamer, 780, 510),
            MakeStation(9, StationType::Fryer, 890, 510),
            MakeStation(10, StationType::Stove, 1000, 510),
            MakeStation(11, StationType::SoyMilkMachine, 160, 65),
            MakeStation(12, StationType::Assembly, 300, 65),
            MakeStation(13, StationType::Serving, 560, 65),
            MakeStation(14, StationType::Assembly, 820, 65),
            MakeStation(15, StationType::Trash, 1030, 65),
            MakeStation(16, StationType::PorkChopSource, 430, 65),
            MakeStation(17, StationType::Marinate, 690, 65),
        };
        level.walls = {MakeWall(560, 290, 240, 120)};
        level.spawn_points = {{390, 420}, {390, 160}};
    } else if (id == LevelId::SakuraCanteen) {
        // 樱花食堂 (v3, spring limited): two cutting boards, one stove, one
        // steamer, sakura decoration and the seasonal qingtuan / sakura cake.
        level.name = "樱花食堂";
        level.target_score = 450;
        level.order_seconds = 50.0F;
        level.max_orders = 3;
        level.spring_season = true;
        level.order_sequence = {RecipeId::Qingtuan, RecipeId::SakuraCake,
                                RecipeId::Salad, RecipeId::GardenVegetables};
        level.stations = {
            MakeStation(1, StationType::GlutinousFlourSource, 90, 510),
            MakeStation(2, StationType::RedBeanSource, 180, 510),
            MakeStation(3, StationType::RiceFlourSource, 270, 510),
            MakeStation(4, StationType::SakuraSource, 360, 510),
            MakeStation(5, StationType::TomatoSource, 450, 510),
            MakeStation(6, StationType::OnionSource, 540, 510),
            MakeStation(7, StationType::CuttingBoard, 640, 510),
            MakeStation(8, StationType::CuttingBoard, 740, 510),
            MakeStation(9, StationType::Steamer, 850, 510),
            MakeStation(10, StationType::Stove, 960, 510),
            MakeStation(11, StationType::PlateSource, 160, 65),
            MakeStation(12, StationType::Assembly, 380, 65),
            MakeStation(13, StationType::Serving, 640, 65),
            MakeStation(14, StationType::Assembly, 880, 65),
            MakeStation(15, StationType::Trash, 1030, 65),
        };
        level.walls = {MakeWall(560, 290, 180, 90)};
        level.spawn_points = {{390, 420}, {390, 160}};
    } else {
        throw std::invalid_argument("Unknown kitchen level");
    }
    return level;
}

KitchenLevel LevelForSession(LevelId id, bool anniversary) {
    KitchenLevel level = BuildLevel(id);
    if (!anniversary) {
        return level;
    }
    // 校庆日 · 1907: same kitchen, faster orders and a higher target.
    level.anniversary = true;
    level.target_score = static_cast<int>(std::ceil(level.target_score * 1.15F / 10.0F)) * 10;
    level.order_seconds = std::max(28.0F, level.order_seconds * 0.8F);
    return level;
}

std::string IngredientName(const Ingredient& ingredient) {
    switch (ingredient) {
        case Ingredient::Tomato: return "番茄";
        case Ingredient::Onion: return "洋葱";
        case Ingredient::Chicken: return "鸡肉";
        case Ingredient::PorkChop: return "猪排";
        case Ingredient::PorkBelly: return "五花肉";
        case Ingredient::Rice: return "米饭";
        case Ingredient::Flour: return "面粉";
        case Ingredient::MeatFilling: return "肉馅";
        case Ingredient::Noodles: return "面条";
        case Ingredient::Scallion: return "葱";
        case Ingredient::Soybean: return "黄豆";
        case Ingredient::GlutinousFlour: return "糯米粉";
        case Ingredient::RedBean: return "豆沙";
        case Ingredient::RiceFlour: return "米粉";
        case Ingredient::Sakura: return "樱花";
    }
    return "未知食材";
}

std::string StationName(StationType type) {
    switch (type) {
        case StationType::TomatoSource: return "番茄箱";
        case StationType::OnionSource: return "洋葱箱";
        case StationType::ChickenSource: return "鸡肉箱";
        case StationType::PorkChopSource: return "猪排箱";
        case StationType::PorkBellySource: return "五花肉箱";
        case StationType::RiceSource: return "米饭箱";
        case StationType::FlourSource: return "面粉箱";
        case StationType::MeatFillingSource: return "肉馅箱";
        case StationType::NoodleSource: return "面条箱";
        case StationType::ScallionSource: return "葱箱";
        case StationType::SoybeanSource: return "黄豆箱";
        case StationType::GlutinousFlourSource: return "糯米粉箱";
        case StationType::RedBeanSource: return "豆沙箱";
        case StationType::RiceFlourSource: return "米粉箱";
        case StationType::SakuraSource: return "樱花箱";
        case StationType::PlateSource: return "餐盘架";
        case StationType::CuttingBoard: return "切配台";
        case StationType::Marinate: return "腌制台";
        case StationType::Stove: return "炉灶";
        case StationType::Fryer: return "煎炸锅";
        case StationType::Braiser: return "炖锅";
        case StationType::Steamer: return "蒸笼";
        case StationType::NoodlePot: return "煮面炉";
        case StationType::SoyMilkMachine: return "豆浆机";
        case StationType::Assembly: return "装盘台";
        case StationType::Serving: return "出餐口";
        case StationType::Trash: return "回收桶";
    }
    return "工位";
}

std::string StationActionName(StationType type) {
    switch (type) {
        case StationType::CuttingBoard: return "切配";
        case StationType::Marinate: return "腌制";
        case StationType::Stove: return "加热";
        case StationType::Fryer: return "煎炸";
        case StationType::Braiser: return "炖煮";
        case StationType::Steamer: return "蒸制";
        case StationType::NoodlePot: return "煮面";
        case StationType::SoyMilkMachine: return "磨浆";
        default: return "处理";
    }
}

std::string HeatName(const HeatState& heat) {
    switch (heat) {
        case HeatState::Raw: return "生";
        case HeatState::Cooked: return "熟";
        case HeatState::Burnt: return "焦";
    }
    return "未知";
}

bool IsSourceStation(StationType type) {
    return static_cast<int>(type) >= static_cast<int>(StationType::TomatoSource) &&
           static_cast<int>(type) <= static_cast<int>(StationType::SakuraSource);
}

Ingredient SourceIngredient(StationType type) {
    switch (type) {
        case StationType::TomatoSource: return Ingredient::Tomato;
        case StationType::OnionSource: return Ingredient::Onion;
        case StationType::ChickenSource: return Ingredient::Chicken;
        case StationType::PorkChopSource: return Ingredient::PorkChop;
        case StationType::PorkBellySource: return Ingredient::PorkBelly;
        case StationType::RiceSource: return Ingredient::Rice;
        case StationType::FlourSource: return Ingredient::Flour;
        case StationType::MeatFillingSource: return Ingredient::MeatFilling;
        case StationType::NoodleSource: return Ingredient::Noodles;
        case StationType::ScallionSource: return Ingredient::Scallion;
        case StationType::SoybeanSource: return Ingredient::Soybean;
        case StationType::GlutinousFlourSource: return Ingredient::GlutinousFlour;
        case StationType::RedBeanSource: return Ingredient::RedBean;
        case StationType::RiceFlourSource: return Ingredient::RiceFlour;
        case StationType::SakuraSource: return Ingredient::Sakura;
        default: return Ingredient::Tomato;
    }
}

bool IsPrepStation(StationType type) {
    return type == StationType::CuttingBoard || type == StationType::Marinate;
}

bool IsHeatedStation(StationType type) {
    switch (type) {
        case StationType::Stove:
        case StationType::Fryer:
        case StationType::Braiser:
        case StationType::Steamer:
        case StationType::NoodlePot:
        case StationType::SoyMilkMachine:
            return true;
        default:
            return false;
    }
}

bool IsProcessorStation(StationType type) {
    return IsPrepStation(type) || IsHeatedStation(type);
}

float ProcessorSeconds(StationType type) {
    switch (type) {
        case StationType::CuttingBoard: return kCutSeconds;
        case StationType::Marinate: return kMarinateSeconds;
        case StationType::Stove: return kCookSeconds;
        case StationType::Fryer: return kFrySeconds;
        case StationType::Braiser: return kBraiseSeconds;
        case StationType::Steamer: return kSteamSeconds;
        case StationType::NoodlePot: return kBoilSeconds;
        case StationType::SoyMilkMachine: return kSoySeconds;
        default: return kCookSeconds;
    }
}

bool IngredientNeedsPrep(Ingredient ingredient) {
    switch (ingredient) {
        case Ingredient::Tomato:
        case Ingredient::Onion:
        case Ingredient::Chicken:
        case Ingredient::PorkBelly:
        case Ingredient::Flour:
        case Ingredient::MeatFilling:
        case Ingredient::Scallion:
            return true;
        default:
            return false;
    }
}

int LevelVersion(LevelId id) {
    switch (id) {
        case LevelId::SunnyKitchen:
        case LevelId::IslandKitchen:
        case LevelId::NightMarket:
            return 1;
        case LevelId::JiadingCanteen:
            return 2;
        case LevelId::SakuraCanteen:
            return 3;
    }
    return 1;
}

int RecipeVersion(RecipeId id) {
    switch (id) {
        case RecipeId::TomatoSoup:
        case RecipeId::FriedChicken:
        case RecipeId::GardenVegetables:
        case RecipeId::Salad:
        case RecipeId::Platter:
            return 1;
        case RecipeId::PorkChop:
        case RecipeId::BraisedPork:
        case RecipeId::PorkRice:
        case RecipeId::ChickenRice:
            return 2;
        case RecipeId::Xiaolongbao:
        case RecipeId::ScallionNoodles:
        case RecipeId::SoyMilkYoutiao:
        case RecipeId::Qingtuan:
        case RecipeId::SakuraCake:
            return 3;
    }
    return 1;
}

}  // namespace kitchen
