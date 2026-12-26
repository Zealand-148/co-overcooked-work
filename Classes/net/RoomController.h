#pragma once

#include <mutex>
#include <unordered_map>

#include "net/Protocol.h"

namespace kitchen {

struct JoinDecision {
    bool accepted{false};
    int player_id{-1};
    std::string token;
    std::string message;
    // Highest sequence already consumed by this seat. A reconnecting or new
    // client continues above it instead of having fresh commands rejected.
    uint64_t last_sequence{0};
};

struct QueuedRequest {
    int player_id{0};
    Command command;
};

// Thread-safe boundary between network workers and Cocos' frame/update thread.
class RoomController {
public:
    RoomController(LevelId level_id, bool coop, bool anniversary = false);

    JoinDecision Join(const std::string& name, const std::string& token);
    void MarkConnected(int player_id, bool connected);
    ActionResult Apply(int player_id, const Command& command);
    void Tick(float elapsed_seconds);
    uint64_t Revision() const;
    GameSnapshot Snapshot() const;
    Json SnapshotMessage() const;

private:
    struct CachedReply {
        uint64_t sequence{0};
        ActionResult result;
        Json command;
    };
    void UpdateConnectionLocked(int player_id, bool connected);
    // Rebuild both the wire JSON and the typed snapshot from the same state.
    // Both caches are keyed by last_revision_ and refreshed lazily.
    void RefreshSnapshotCacheLocked() const;
    GameSession session_;
    bool coop_{false};
    std::array<CachedReply, 2> cached_replies_;
    uint64_t elapsed_ticks_{0};
    float accumulator_{0.0F};
    std::array<std::string, 2> reconnect_tokens_;
    float disconnect_deadline_{0.0F};
    mutable uint64_t last_revision_{UINT64_MAX};
    mutable std::mutex mutex_;
    mutable Json cached_snapshot_;
    mutable GameSnapshot cached_state_;
};

}  // namespace kitchen
