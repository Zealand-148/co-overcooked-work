#include "Protocol.h"

#include <set>
#include <stdexcept>

namespace kitchen {

namespace {

template <typename T>
T Checked(const Json& parent, const char* key) {
    if (!parent.contains(key)) {
        throw std::invalid_argument(std::string("Missing field: ") + key);
    }
    return parent.at(key).get<T>();
}

float FiniteFloat(const Json& parent, const char* key, float minimum, float maximum) {
    const float value = Checked<float>(parent, key);
    if (!std::isfinite(value) || value < minimum || value > maximum) {
        throw std::invalid_argument(std::string("Invalid numeric field: ") + key);
    }
    return value;
}

// nlohmann::json destroys nested values recursively. A small malicious frame
// (well under the 128 KiB packet limit) can nest tens of thousands of arrays
// and overflow the stack while parsing, destroying or re-serializing the
// value. Bound the container nesting before handing bytes to the parser.
void CheckNestingDepth(const std::string& bytes) {
    size_t depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (const char c : bytes) {
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            if (++depth > kMaxJsonNestingDepth) {
                throw std::invalid_argument("JSON nesting exceeds protocol limit");
            }
        } else if ((c == '}' || c == ']') && depth > 0) {
            --depth;
        }
    }
}

}  // namespace

std::string EncodeMessage(const Json& message) {
    const std::string bytes = message.dump();
    if (bytes.size() > kMaxPacketBytes) {
        throw std::length_error("Packet exceeds protocol limit");
    }
    return bytes;
}

Json DecodeMessage(const std::string& bytes) {
    if (bytes.empty() || bytes.size() > kMaxPacketBytes) {
        throw std::invalid_argument("Empty, oversized or malformed packet");
    }
    // Must run before accept/parse: those are recursive too.
    CheckNestingDepth(bytes);
    if (!Json::accept(bytes)) {
        throw std::invalid_argument("Empty, oversized or malformed packet");
    }
    const Json value = Json::parse(bytes);
    if (!value.is_object() || !value.contains("type") || !value.at("type").is_string()) {
        throw std::invalid_argument("Packet requires a string type");
    }
    if (value.contains("protocol") && value.at("protocol") != kProtocolVersion) {
        throw std::invalid_argument("Unsupported protocol version");
    }
    return value;
}

Json ItemToJson(const Item& item) {
    Json foods = Json::array();
    if (item.kind == ItemKind::Plate) {
        for (const Item& food : item.foods) {
            foods.push_back(ItemToJson(food));
        }
    }
    return {{"kind", item.kind == ItemKind::Plate ? "plate" : "food"},
            {"ingredient", static_cast<int>(item.ingredient)},
            {"chopped", item.chopped},
            {"heat", static_cast<int>(item.heat)},
            {"contributors", Json::array({item.contributors[0], item.contributors[1]})},
            {"foods", std::move(foods)}};
}

Item ItemFromJson(const Json& value) {
    if (!value.is_object()) {
        throw std::invalid_argument("Item must be an object");
    }
    const std::string kind = Checked<std::string>(value, "kind");
    Item item;
    if (kind == "plate") {
        item = Item::Plate();
        if (value.contains("foods")) {
            if (!value.at("foods").is_array() || value.at("foods").size() > kMaxFoodItems) {
                throw std::invalid_argument("Invalid plate contents");
            }
            for (const Json& food : value.at("foods")) {
                item.foods.push_back(ItemFromJson(food));
            }
        }
    } else if (kind == "food") {
        item = Item::Food(Ingredient::Tomato);
        const int ingredient = Checked<int>(value, "ingredient");
        if (ingredient < static_cast<int>(Ingredient::Tomato) ||
            ingredient > static_cast<int>(Ingredient::Sakura)) {
            throw std::invalid_argument("Invalid ingredient");
        }
        item.ingredient = static_cast<Ingredient>(ingredient);
    } else {
        throw std::invalid_argument("Invalid item kind");
    }
    item.chopped = Checked<bool>(value, "chopped");
    const int heat = Checked<int>(value, "heat");
    if (heat < 0 || heat > 2) {
        throw std::invalid_argument("Invalid heat state");
    }
    item.heat = static_cast<HeatState>(heat);
    if (value.contains("contributors")) {
        const Json& contributors = value.at("contributors");
        if (!contributors.is_array() || contributors.size() > 2) {
            throw std::invalid_argument("Invalid item contributors");
        }
        for (size_t i = 0; i < contributors.size(); ++i) {
            if (!contributors[i].is_boolean()) {
                throw std::invalid_argument("Invalid item contributors");
            }
            item.contributors[i] = contributors[i].get<bool>();
        }
    }
    if (item.kind == ItemKind::Plate &&
        std::any_of(item.foods.begin(), item.foods.end(),
                    [](const Item& food) { return food.kind != ItemKind::Food; })) {
        throw std::invalid_argument("Nested plate is not allowed");
    }
    return item;
}

Json SnapshotToJson(const GameSession& session, uint64_t elapsed_ticks) {
    Json snapshot = {
        {"revision", session.revision()}, {"level", static_cast<int>(session.level().id)},
        {"phase", static_cast<int>(session.phase())}, {"remaining", session.remaining_seconds()},
        {"score", session.score()}, {"target", session.level().target_score},
        {"won", session.won()}, {"anniversary", session.anniversary()},
        {"ticks", elapsed_ticks},
        {"players", Json::array()}, {"stations", Json::array()}, {"orders", Json::array()},
        {"events", session.event_log()}};
    for (const Player& player : session.players()) {
        Json value = {{"id", player.id}, {"name", player.name}, {"x", player.position.x},
                      {"y", player.position.y}, {"connected", player.connected},
                      {"ready", player.ready}, {"held", nullptr}};
        if (player.held_item.has_value()) {
            value["held"] = ItemToJson(*player.held_item);
        }
        snapshot["players"].push_back(std::move(value));
    }
    for (const Station& station : session.stations()) {
        Json value = {{"id", station.id}, {"type", static_cast<int>(station.type)},
                      {"x", station.center.x}, {"y", station.center.y},
                      {"hx", station.half_size.x}, {"hy", station.half_size.y},
                      {"elapsed", station.elapsed}, {"item", nullptr}};
        if (station.item.has_value()) {
            value["item"] = ItemToJson(*station.item);
        }
        snapshot["stations"].push_back(std::move(value));
    }
    for (const Order& order : session.orders()) {
        snapshot["orders"].push_back(
            {{"id", order.id}, {"recipe", static_cast<int>(order.recipe)},
             {"remaining", order.remaining_seconds},
             {"initial", order.initial_seconds},
             {"contributors", Json::array({order.contributors[0], order.contributors[1]})}});
    }
    return snapshot;
}

GameSnapshot SnapshotFromJson(const Json& value) {
    if (!value.is_object()) {
        throw std::invalid_argument("Snapshot must be an object");
    }
    GameSnapshot snapshot;
    snapshot.revision = Checked<uint64_t>(value, "revision");
    const int level = Checked<int>(value, "level");
    if (level < static_cast<int>(LevelId::SunnyKitchen) ||
        level > static_cast<int>(LevelId::SakuraCanteen)) {
        throw std::invalid_argument("Unknown level");
    }
    snapshot.level_id = static_cast<LevelId>(level);
    if (value.contains("anniversary")) {
        if (!value.at("anniversary").is_boolean()) {
            throw std::invalid_argument("Invalid anniversary flag");
        }
        snapshot.anniversary = value.at("anniversary").get<bool>();
    }
    const int phase = Checked<int>(value, "phase");
    if (phase < 0 || phase > 3) {
        throw std::invalid_argument("Unknown phase");
    }
    snapshot.phase = static_cast<Phase>(phase);
    snapshot.remaining_seconds = FiniteFloat(value, "remaining", 0.0F, 900.0F);
    snapshot.score = Checked<int>(value, "score");
    snapshot.target_score = Checked<int>(value, "target");
    if (snapshot.score < 0 || snapshot.target_score < 0) {
        throw std::invalid_argument("Negative score");
    }
    snapshot.won = Checked<bool>(value, "won");
    const KitchenLevel definition = LevelForSession(snapshot.level_id, snapshot.anniversary);
    // The UI trusts the host snapshot for the score display and result title.
    // A target, remaining time or won flag that contradicts the level rules is
    // a corrupted/tampered payload, not a valid game state.
    if (snapshot.target_score != definition.target_score) {
        throw std::invalid_argument("Snapshot target does not match the level definition");
    }
    if (snapshot.remaining_seconds > definition.duration_seconds) {
        throw std::invalid_argument("Snapshot remaining time exceeds the level duration");
    }
    if (snapshot.won != (snapshot.score >= snapshot.target_score)) {
        throw std::invalid_argument("Snapshot won flag contradicts the score");
    }
    const Json& players = value.at("players");
    if (!players.is_array() || players.size() < 1 || players.size() > 2) {
        throw std::invalid_argument("Snapshot must have 1 or 2 players");
    }
    for (const Json& entry : players) {
        Player player;
        player.id = Checked<int>(entry, "id");
        // Seats are dense and ordered; a forged or duplicated id would make
        // the UI look up the wrong role or render two identical players.
        if (player.id != static_cast<int>(snapshot.players.size())) {
            throw std::invalid_argument("Invalid or duplicate player id");
        }
        player.name = Checked<std::string>(entry, "name").substr(0, 24);
        player.position = {FiniteFloat(entry, "x", -100.0F, 2000.0F),
                           FiniteFloat(entry, "y", -100.0F, 1000.0F)};
        player.connected = Checked<bool>(entry, "connected");
        player.ready = Checked<bool>(entry, "ready");
        if (!entry.at("held").is_null()) {
            player.held_item = ItemFromJson(entry.at("held"));
        }
        snapshot.players.push_back(std::move(player));
    }
    const Json& stations = value.at("stations");
    if (!stations.is_array() || stations.size() != definition.stations.size()) {
        throw std::invalid_argument("Unexpected station collection");
    }
    for (size_t i = 0; i < stations.size(); ++i) {
        Station station = definition.stations[i];
        const Json& entry = stations[i];
        if (Checked<int>(entry, "id") != station.id ||
            Checked<int>(entry, "type") != static_cast<int>(station.type) ||
            FiniteFloat(entry, "x", 0.0F, 2000.0F) != station.center.x ||
            FiniteFloat(entry, "y", 0.0F, 1000.0F) != station.center.y ||
            FiniteFloat(entry, "hx", 0.0F, 2000.0F) != station.half_size.x ||
            FiniteFloat(entry, "hy", 0.0F, 2000.0F) != station.half_size.y) {
            throw std::invalid_argument("Station layout mismatch");
        }
        station.elapsed = FiniteFloat(entry, "elapsed", 0.0F, kBurnSeconds + 1.0F);
        if (!entry.at("item").is_null()) {
            station.item = ItemFromJson(entry.at("item"));
        }
        snapshot.stations.push_back(std::move(station));
    }
    const Json& orders = value.at("orders");
    if (!orders.is_array() || orders.size() > 8) {
        throw std::invalid_argument("Invalid order collection");
    }
    std::set<uint64_t> seen_order_ids;
    for (const Json& entry : orders) {
        const uint64_t order_id = Checked<uint64_t>(entry, "id");
        if (order_id == 0 || !seen_order_ids.insert(order_id).second) {
            throw std::invalid_argument("Invalid or duplicate order id");
        }
        Order order{order_id, static_cast<RecipeId>(Checked<int>(entry, "recipe")),
                    FiniteFloat(entry, "remaining", 0.0F, 900.0F),
                    FiniteFloat(entry, "initial", 1.0F, 900.0F), {{false, false}}};
        if (entry.contains("contributors")) {
            const Json& contributors = entry.at("contributors");
            if (!contributors.is_array() || contributors.size() != 2) {
                throw std::invalid_argument("Invalid order contributors");
            }
            for (size_t i = 0; i < contributors.size(); ++i) {
                if (!contributors[i].is_boolean()) {
                    throw std::invalid_argument("Invalid order contributors");
                }
                order.contributors[i] = contributors[i].get<bool>();
            }
        }
        if (order.recipe < RecipeId::TomatoSoup || order.recipe > RecipeId::SakuraCake) {
            throw std::invalid_argument("Invalid recipe");
        }
        if (order.initial_seconds > definition.order_seconds + 0.01F) {
            throw std::invalid_argument("Order initial time exceeds the level order window");
        }
        if (order.remaining_seconds > order.initial_seconds) {
            throw std::invalid_argument("Order remaining time exceeds its initial time");
        }
        snapshot.orders.push_back(order);
    }
    if (!value.at("events").is_array() || value.at("events").size() > kMaxLogEntries) {
        throw std::invalid_argument("Invalid event log");
    }
    snapshot.event_log = value.at("events").get<std::vector<std::string>>();
    return snapshot;
}

Json CommandToJson(const Command& command) {
    return {{"protocol", kProtocolVersion}, {"type", "command"}, {"action", command.type},
            {"sequence", command.sequence}, {"x", command.x}, {"y", command.y},
            {"flag", command.flag}};
}

Command CommandFromJson(const Json& value) {
    if (Checked<std::string>(value, "type") != "command") {
        throw std::invalid_argument("Expected command");
    }
    Command command;
    command.type = Checked<std::string>(value, "action");
    command.sequence = Checked<uint64_t>(value, "sequence");
    command.x = FiniteFloat(value, "x", -1.0F, 1.0F);
    command.y = FiniteFloat(value, "y", -1.0F, 1.0F);
    command.flag = Checked<bool>(value, "flag");
    const std::vector<std::string> allowed{"move", "interact", "ready", "start", "pause",
                                            "restart", "leave"};
    if (std::find(allowed.begin(), allowed.end(), command.type) == allowed.end() ||
        command.sequence == 0) {
        throw std::invalid_argument("Unknown action or zero sequence");
    }
    return command;
}

}  // namespace kitchen
