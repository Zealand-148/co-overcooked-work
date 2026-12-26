#pragma once

#include <cstdint>
#include <string>

#include "json.hpp"
#include "core/GameSession.h"

namespace kitchen {

using Json = nlohmann::json;

constexpr size_t kMaxPacketBytes = 128 * 1024;
constexpr size_t kMaxFoodItems = 4;
constexpr int kMaxLogEntries = 40;
// Deepest container nesting a packet may use. Legitimate messages stay well
// below this; the cap keeps recursive JSON destruction off the stack limit.
constexpr size_t kMaxJsonNestingDepth = 32;

struct Command {
    std::string type;
    uint64_t sequence{0};
    float x{0.0F};
    float y{0.0F};
    bool flag{false};
};

struct GameSnapshot {
    uint64_t revision{0};
    LevelId level_id{LevelId::SunnyKitchen};
    Phase phase{Phase::Lobby};
    float remaining_seconds{0.0F};
    int score{0};
    int target_score{0};
    bool won{false};
    // 1907 anniversary rule variant reported by the authoritative host.
    bool anniversary{false};
    std::vector<Player> players;
    std::vector<Station> stations;
    std::vector<Order> orders;
    std::vector<std::string> event_log;
};

std::string EncodeMessage(const Json& message);
// Throws std::invalid_argument on invalid UTF-8/JSON, oversized input or bad schema.
Json DecodeMessage(const std::string& bytes);

Json ItemToJson(const Item& item);
Item ItemFromJson(const Json& value);
Json SnapshotToJson(const GameSession& session, uint64_t elapsed_ticks);
GameSnapshot SnapshotFromJson(const Json& value);

Json CommandToJson(const Command& command);
Command CommandFromJson(const Json& value);

}  // namespace kitchen
