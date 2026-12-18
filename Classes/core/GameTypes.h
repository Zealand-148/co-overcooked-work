#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kitchen {

constexpr int kProtocolVersion = 1;
constexpr uint16_t kDefaultPort = 47077;
constexpr float kFixedStep = 1.0F / 30.0F;
constexpr float kPlayerRadius = 18.0F;
constexpr float kPlayerSpeed = 175.0F;
constexpr float kInteractRange = 66.0F;
constexpr float kCutSeconds = 2.5F;
constexpr float kCookSeconds = 4.0F;
constexpr float kBurnSeconds = 8.0F;
// How long the host keeps a disconnected guest's seat and reconnect token.
constexpr float kReconnectRetentionSeconds = 60.0F;

struct Vec2 {
    float x{0.0F};
    float y{0.0F};

    Vec2 operator+(const Vec2& rhs) const { return {x + rhs.x, y + rhs.y}; }
    Vec2 operator*(float scale) const { return {x * scale, y * scale}; }
};

inline float DistanceSquared(const Vec2& a, const Vec2& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return dx * dx + dy * dy;
}

inline Vec2 ClampDirection(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return {};
    }
    const float length_squared = x * x + y * y;
    if (length_squared <= 1.0F) {
        return {x, y};
    }
    const float inverse_length = 1.0F / std::sqrt(length_squared);
    return {x * inverse_length, y * inverse_length};
}

enum class LevelId { SunnyKitchen = 1, IslandKitchen = 2 };
enum class Phase { Lobby, Playing, Paused, Finished };
enum class StationType {
    TomatoSource,
    OnionSource,
    ChickenSource,
    PlateSource,
    CuttingBoard,
    Stove,
    Assembly,
    Serving,
    Trash,
};
enum class Ingredient { Tomato, Onion, Chicken };
enum class HeatState { Raw, Cooked, Burnt };
enum class ItemKind { Food, Plate };
enum class RecipeId { TomatoSoup, FriedChicken, GardenVegetables };
enum class RejectCode {
    None,
    BadMessage,
    WrongPhase,
    InvalidPlayer,
    DuplicateRequest,
    InvalidStation,
    OutOfRange,
    HandsFull,
    HandsEmpty,
    StationOccupied,
    StationEmpty,
    NeedsFood,
    NeedsPlate,
    NotReady,
    WrongRecipe,
    OrderUnavailable,
    InvalidDirection,
};

struct Item {
    ItemKind kind{ItemKind::Food};
    Ingredient ingredient{Ingredient::Tomato};
    bool chopped{false};
    HeatState heat{HeatState::Raw};
    std::vector<Item> foods;

    static Item Food(Ingredient ingredient);
    static Item Plate();
    bool IsBurnt() const;
};

struct Player {
    int id{0};
    std::string name;
    Vec2 position;
    Vec2 direction;
    std::optional<Item> held_item;
    bool connected{true};
    bool ready{false};
};

struct Station {
    int id{0};
    StationType type{StationType::Assembly};
    Vec2 center;
    Vec2 half_size{34.0F, 30.0F};
    std::optional<Item> item;
    float elapsed{0.0F};
};

struct Rect {
    Vec2 center;
    Vec2 half_size;
};

struct Order {
    uint64_t id{0};
    RecipeId recipe{RecipeId::TomatoSoup};
    float remaining_seconds{0.0F};
    float initial_seconds{0.0F};
};

struct KitchenLevel {
    LevelId id{LevelId::SunnyKitchen};
    std::string name;
    Vec2 world_size{1120.0F, 580.0F};
    float duration_seconds{180.0F};
    int target_score{400};
    float order_seconds{55.0F};
    int max_orders{3};
    std::vector<RecipeId> order_sequence;
    std::vector<Station> stations;
    std::vector<Rect> walls;
    std::vector<Vec2> spawn_points;
};

struct ScoreResult {
    int score_delta{0};
    uint64_t order_id{0};
    bool served{false};
    bool won{false};
};

}  // namespace kitchen
