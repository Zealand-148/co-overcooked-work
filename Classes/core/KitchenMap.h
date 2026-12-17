#pragma once

#include "GameTypes.h"

namespace kitchen {

// Immutable level definitions are separate from mutable session stations.
KitchenLevel BuildLevel(LevelId id);
std::string IngredientName(const Ingredient& ingredient);
std::string StationName(StationType type);
std::string HeatName(const HeatState& heat);

}  // namespace kitchen
