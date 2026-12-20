#pragma once

#include <deque>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "KitchenMap.h"
#include "Recipe.h"

namespace kitchen {

struct ActionResult {
    bool accepted{false};
    RejectCode code{RejectCode::None};
    std::string message;

    static ActionResult Ok(std::string message = "操作成功");
    static ActionResult Reject(RejectCode code, std::string message);
};

class GameSession {
public:
    explicit GameSession(LevelId level_id, int player_count = 1, bool anniversary = false);

    void Reset();
    ActionResult SetReady(int player_id, bool ready);
    ActionResult StartGame(int requesting_player_id);
    ActionResult SetPaused(int requesting_player_id, bool paused);
    ActionResult SetDirection(int player_id, float x, float y);
    void SetConnected(int player_id, bool connected);
    ActionResult Interact(int player_id);
    void Tick(float delta_seconds);

    const KitchenLevel& level() const { return level_; }
    Phase phase() const { return phase_; }
    int score() const { return score_; }
    bool won() const { return score_ >= level_.target_score; }
    bool anniversary() const { return level_.anniversary; }
    bool spring_season() const { return level_.spring_season; }
    uint64_t revision() const { return revision_; }
    float remaining_seconds() const { return remaining_seconds_; }
    const std::vector<Player>& players() const { return players_; }
    const std::vector<Station>& stations() const { return stations_; }
    const std::deque<Order>& orders() const { return orders_; }
    const std::vector<std::string>& event_log() const { return event_log_; }

private:
    bool IsWalkable(const Vec2& position) const;
    bool CanInteract(const Player& player, const Station& station) const;
    ActionResult HandleIngredientSource(Player& player, Station& station);
    ActionResult HandlePlateSource(Player& player);
    ActionResult HandleTrash(Player& player);
    ActionResult HandleProcessor(Player& player, Station& station);
    ActionResult HandleAssembly(Player& player, Station& station);
    ActionResult HandleServing(Player& player);
    void AdvanceStation(Station& station, float delta_seconds);
    void AddEvent(std::string event);
    void SpawnInitialOrders();

    KitchenLevel level_;
    Phase phase_{Phase::Lobby};
    int player_count_{1};
    int score_{0};
    uint64_t revision_{0};
    float remaining_seconds_{0.0F};
    int winner_{0};
    size_t next_recipe_index_{0};
    uint64_t next_order_id_{1};
    std::vector<Player> players_;
    std::vector<Station> stations_;
    std::deque<Order> orders_;
    std::vector<std::string> event_log_;
};

}  // namespace kitchen
