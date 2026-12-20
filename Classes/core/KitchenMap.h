#pragma once

#include "GameTypes.h"

namespace kitchen {

// Immutable level definitions are separate from mutable session stations.
KitchenLevel BuildLevel(LevelId id);
// Applies the 1907 anniversary rule variant (faster orders, higher target).
KitchenLevel LevelForSession(LevelId id, bool anniversary);
std::string IngredientName(const Ingredient& ingredient);
std::string StationName(StationType type);
std::string StationActionName(StationType type);
std::string HeatName(const HeatState& heat);

// Station classification shared by the rule engine and the UI renderers.
bool IsSourceStation(StationType type);
Ingredient SourceIngredient(StationType type);
bool IsProcessorStation(StationType type);
bool IsPrepStation(StationType type);
bool IsHeatedStation(StationType type);
float ProcessorSeconds(StationType type);
// True for ingredients that must pass the cutting board before a hot station
// (tomato, onion, chicken, pork belly, flour, meat filling, scallion).
bool IngredientNeedsPrep(Ingredient ingredient);

// Menu metadata: which menu version introduced a canteen or a recipe.
int LevelVersion(LevelId id);
int RecipeVersion(RecipeId id);

}  // namespace kitchen
