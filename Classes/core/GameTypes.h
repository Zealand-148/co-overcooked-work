#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kitchen {

// v2: Tongji campus menu. Adds cold dishes, braised/fried/steamed/boiled
// processors, five campus canteens, per-item/order contributor tracking for
// the "同舟共济" co-op bonus, spring-season recipes and the 1907 anniversary
// rule variant. Both LAN peers must run the same protocol version.
constexpr int kProtocolVersion = 2;
// Both seats contributing to the same served plate awards +20% on co-op.
constexpr int kCoopBonusPercent = 20;
constexpr uint16_t kDefaultPort = 47077;
constexpr float kFixedStep = 1.0F / 30.0F;
constexpr float kPlayerRadius = 18.0F;
constexpr float kPlayerSpeed = 175.0F;
constexpr float kInteractRange = 66.0F;
constexpr float kCutSeconds = 2.5F;
constexpr float kMarinateSeconds = 3.0F;
constexpr float kCookSeconds = 4.0F;
constexpr float kFrySeconds = 4.5F;
constexpr float kBraiseSeconds = 6.0F;
constexpr float kSteamSeconds = 5.0F;
constexpr float kBoilSeconds = 3.5F;
constexpr float kSoySeconds = 3.0F;
// After a dish is ready it stays fresh for this long before burning.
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

// Five campus canteens: three from v1 (light menu), one from v2 (signature
// dishes) and one from v3 (spring sakura canteen).
enum class LevelId {
    SunnyKitchen = 1,     // 学苑食堂
    IslandKitchen = 2,    // 西苑食堂
    NightMarket = 3,      // 同济夜宵档
    JiadingCanteen = 4,   // 嘉定校区食堂
    SakuraCanteen = 5,    // 樱花食堂
};
enum class Phase { Lobby, Playing, Paused, Finished };
enum class StationType {
    // Ingredient crates. Every crate maps to exactly one Ingredient.
    TomatoSource,
    OnionSource,
    ChickenSource,
    PorkChopSource,
    PorkBellySource,
    RiceSource,
    FlourSource,
    MeatFillingSource,
    NoodleSource,
    ScallionSource,
    SoybeanSource,
    GlutinousFlourSource,
    RedBeanSource,
    RiceFlourSource,
    SakuraSource,
    PlateSource,
    // Prep stations: finish raw food without heat.
    CuttingBoard,
    Marinate,
    // Heated stations: raw -> cooked -> burnt.
    Stove,
    Fryer,
    Braiser,
    Steamer,
    NoodlePot,
    SoyMilkMachine,
    Assembly,
    Serving,
    Trash,
};
enum class Ingredient {
    Tomato,
    Onion,
    Chicken,
    PorkChop,
    PorkBelly,
    Rice,
    Flour,
    MeatFilling,
    Noodles,
    Scallion,
    Soybean,
    GlutinousFlour,
    RedBean,
    RiceFlour,
    Sakura,
};
enum class HeatState { Raw, Cooked, Burnt };
enum class ItemKind { Food, Plate };
enum class RecipeId {
    TomatoSoup,
    FriedChicken,
    GardenVegetables,
    Salad,
    Platter,
    PorkChop,
    BraisedPork,
    PorkRice,
    ChickenRice,
    Xiaolongbao,
    ScallionNoodles,
    SoyMilkYoutiao,
    Qingtuan,
    SakuraCake,
};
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
    // Prep flag: chopped at the cutting board or marinated at the marinade bar.
    bool chopped{false};
    HeatState heat{HeatState::Raw};
    std::vector<Item> foods;
    // Seats that handled this food/plate (source, processing, assembly, serving).
    std::array<bool, 2> contributors{{false, false}};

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
    // Seats that contributed to the plate delivered for this order.
    std::array<bool, 2> contributors{{false, false}};
};

struct KitchenLevel {
    LevelId id{LevelId::SunnyKitchen};
    std::string name;
    Vec2 world_size{1120.0F, 580.0F};
    float duration_seconds{180.0F};
    int target_score{400};
    float order_seconds{55.0F};
    int max_orders{3};
    // Spring season: sakura canteen unlocks seasonal recipes and petals.
    bool spring_season{false};
    // 1907 anniversary variant: faster orders and a higher target score.
    bool anniversary{false};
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
