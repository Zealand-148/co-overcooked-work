#pragma once

#include "GameTypes.h"

namespace kitchen {

struct Recipe {
    RecipeId id;
    std::string name;
    std::vector<Item> required_foods;
    int points;
    std::string instructions;
    // Short ingredient + process summary shown directly on each order card.
    std::string brief;
    // Preferred order countdown in seconds. 0 means the level default applies;
    // a level may shorten it further (for example the 35 s night market).
    float order_seconds{0.0F};
};

class RecipeBook {
public:
    static const Recipe& Get(RecipeId id);
    static std::vector<Recipe> All();
    // Exact multiset match: no missing, extra or incorrectly processed food.
    static bool Matches(const Item& plate, RecipeId id);
    static std::string PlateDescription(const Item& plate);
};

}  // namespace kitchen
