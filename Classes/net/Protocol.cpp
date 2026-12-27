#include "Protocol.h"

#include <limits>
#include <set>
#include <stdexcept>
#include <type_traits>

namespace kitchen {

namespace {

// 模板统一读取必填字段。JSON 库默认允许数字间隐式转换，需要先挡住负序号转无符号、
// 小数截成枚举值等情况，再交给各自规则校验数值范围。
template <typename T>
T Checked(const Json& parent, const char* key) {
    if (!parent.contains(key)) {
        throw std::invalid_argument(std::string("Missing field: ") + key);
    }
    const Json& field = parent.at(key);
    if constexpr (std::is_same_v<T, uint64_t>) {
        if (!field.is_number_integer() || (!field.is_number_unsigned() && field.get<int64_t>() < 0)) {
            throw std::invalid_argument(std::string("Invalid unsigned field: ") + key);
        }
    } else if constexpr (std::is_same_v<T, int>) {
        if (!field.is_number_integer() ||
            (field.is_number_unsigned() && field.get<uint64_t>() > std::numeric_limits<int>::max()) ||
            (!field.is_number_unsigned() && (field.get<int64_t>() < std::numeric_limits<int>::min() ||
                                              field.get<int64_t>() > std::numeric_limits<int>::max()))) {
            throw std::invalid_argument(std::string("Invalid integer field: ") + key);
        }
    } else if constexpr (std::is_same_v<T, bool>) {
        if (!field.is_boolean()) {
            throw std::invalid_argument(std::string("Expected boolean: ") + key);
        }
    } else if constexpr (std::is_same_v<T, float>) {
        if (!field.is_number()) {
            throw std::invalid_argument(std::string("Expected number: ") + key);
        }
    }
    return field.get<T>();
}

float FiniteFloat(const Json& parent, const char* key, float minimum, float maximum) {
    const float value = Checked<float>(parent, key);
    if (!std::isfinite(value) || value < minimum || value > maximum) {
        throw std::invalid_argument(std::string("Invalid numeric field: ") + key);
    }
    return value;
}

// 在解析器构造嵌套对象前先线性扫描，避免深层递归耗尽栈空间。
// 字符串里的括号不计入深度，escaped 保证转义引号不会提前结束字符串。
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
    // 深度检查要早于 accept 和 parse，此处先验证外层消息，再按 type 分派。
    CheckNestingDepth(bytes);
    if (!Json::accept(bytes)) {
        throw std::invalid_argument("Empty, oversized or malformed packet");
    }
    const Json value = Json::parse(bytes);
    if (!value.is_object() || !value.contains("type") || !value.at("type").is_string()) {
        throw std::invalid_argument("Packet requires a string type");
    }
    // 同一枚举值在旧版对应不同食材，缺少版本号也不能推测为兼容。
    if (Checked<int>(value, "protocol") != kProtocolVersion) {
        throw std::invalid_argument("Unsupported protocol version");
    }
    return value;
}

// 餐盘组合多个食材，复用同一套食材序列化。读取时还要拒绝餐盘嵌套餐盘。
Json ItemToJson(const Item& item) {
    Json foods = Json::array();
    if (item.kind == ItemKind::Plate) {
        for (const Item& food : item.foods) {
            foods.push_back(ItemToJson(food));
        }
    }
    return {{"kind", item.kind == ItemKind::Plate ? "plate" : "food"},
            {"ingredient", static_cast<int>(item.ingredient)},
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
        item = Item::Food(Ingredient::PorkChop);
        const int ingredient = Checked<int>(value, "ingredient");
        if (ingredient < static_cast<int>(Ingredient::PorkChop) ||
            ingredient >= static_cast<int>(Ingredient::None)) {
            throw std::invalid_argument("Invalid ingredient");
        }
        item.ingredient = static_cast<Ingredient>(ingredient);
    } else {
        throw std::invalid_argument("Invalid item kind");
    }
    if (item.kind == ItemKind::Plate &&
        std::any_of(item.foods.begin(), item.foods.end(),
                    [](const Item& food) { return food.kind != ItemKind::Food; })) {
        throw std::invalid_argument("Nested plate is not allowed");
    }
    return item;
}

// 只采集规则层公开的只读视图，保留物品缺席与空餐盘的区别，分别编码为 null 和 plate。
Json SnapshotToJson(const GameSession& session, uint64_t elapsed_ticks) {
    Json menu = Json::array();
    for (RecipeId recipe : session.level().order_sequence) {
        menu.push_back(static_cast<int>(recipe));
    }
    Json snapshot = {
        {"revision", session.revision()}, {"level", static_cast<int>(session.level().id)},
        {"menu", std::move(menu)},
        {"phase", static_cast<int>(session.phase())}, {"remaining", session.remaining_seconds()},
        {"revenue", session.revenue()}, {"target", session.level().target_revenue},
        {"won", session.won()}, {"mission_completed", session.mission_completed()},
        {"ticks", elapsed_ticks}, {"next_customer", session.next_customer()},
        {"players", Json::array()}, {"stations", Json::array()}, {"orders", Json::array()},
        {"events", session.event_log()}};
    for (const Player& player : session.players()) {
        Json value = {{"id", player.id}, {"name", player.name}, {"x", player.position.x},
                      {"y", player.position.y}, {"connected", player.connected},
                      {"ready", player.ready}, {"facing", static_cast<int>(player.facing)},
                      {"stamina", player.stamina}, {"exhausted", player.exhausted}, {"held", nullptr}};
        if (player.held_item.has_value()) {
            value["held"] = ItemToJson(*player.held_item);
        }
        snapshot["players"].push_back(std::move(value));
    }
    for (const Station& station : session.stations()) {
        Json value = {{"id", station.id}, {"type", static_cast<int>(station.type)},
                      {"x", station.center.x}, {"y", station.center.y},
                      {"hx", station.half_size.x}, {"hy", station.half_size.y},
                      {"second", static_cast<int>(station.second)}, {"portions", station.portions},
                      {"elapsed", station.elapsed}, {"item", nullptr}};
        if (station.item.has_value()) {
            value["item"] = ItemToJson(*station.item);
        }
        snapshot["stations"].push_back(std::move(value));
    }
    for (const Order& order : session.orders()) {
        snapshot["orders"].push_back({{"id", order.id}, {"recipe", static_cast<int>(order.recipe)},
                                      {"remaining", order.remaining_seconds},
                                      {"initial", order.initial_seconds}});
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
    if (level < 1 || level > 2) {
        throw std::invalid_argument("Unknown level");
    }
    snapshot.level_id = static_cast<LevelId>(level);
    const Json& menu = value.at("menu");
    if (!menu.is_array()) {
        throw std::invalid_argument("Invalid daily menu");
    }
    for (const Json& entry : menu) {
        const Json wrapped = {{"recipe", entry}};
        snapshot.menu.push_back(static_cast<RecipeId>(Checked<int>(wrapped, "recipe")));
    }
    if (!ValidDailyMenu(snapshot.level_id, snapshot.menu)) {
        throw std::invalid_argument("Invalid daily menu");
    }
    const int phase = Checked<int>(value, "phase");
    if (phase < 0 || phase > 3) {
        throw std::invalid_argument("Unknown phase");
    }
    snapshot.phase = static_cast<Phase>(phase);
    snapshot.remaining_seconds = FiniteFloat(value, "remaining", 0.0F, 900.0F);
    snapshot.next_customer = Checked<uint64_t>(value, "next_customer");
    if (!snapshot.next_customer || (snapshot.phase == Phase::Lobby && snapshot.next_customer != 1))
        throw std::invalid_argument("Invalid waiting customer");
    snapshot.revenue = Checked<int>(value, "revenue");
    snapshot.target_revenue = Checked<int>(value, "target");
    if (snapshot.revenue < 0 || snapshot.target_revenue < 0) {
        throw std::invalid_argument("Negative revenue");
    }
    snapshot.won = Checked<bool>(value, "won");
    snapshot.mission_completed = Checked<bool>(value, "mission_completed");
    const KitchenLevel definition = BuildLevel(snapshot.level_id, snapshot.menu);
    // 营业额、时长和达标结果在界面中相互关联，用本地关卡定义交叉检查。
    if (snapshot.target_revenue != definition.target_revenue) {
        throw std::invalid_argument("Snapshot target does not match the level definition");
    }
    if (snapshot.remaining_seconds > definition.duration_seconds) {
        throw std::invalid_argument("Snapshot remaining time exceeds the level duration");
    }
    if (snapshot.won != (snapshot.revenue >= snapshot.target_revenue)) {
        throw std::invalid_argument("Snapshot won flag contradicts the revenue");
    }
    // 完成任务意味着至少成功交过一次指定菜品并拿到奖励，回到大厅后该标记必须清零。
    const bool mission_available = std::find(snapshot.menu.begin(), snapshot.menu.end(),
                                              definition.mission_recipe) != snapshot.menu.end();
    if (snapshot.mission_completed &&
        (snapshot.phase == Phase::Lobby || !mission_available ||
         snapshot.revenue < RecipeBook::Get(definition.mission_recipe).price + kMissionBonus)) {
        throw std::invalid_argument("Mission completion contradicts the revenue or phase");
    }
    const Json& players = value.at("players");
    if (!players.is_array() || players.size() < 1 || players.size() > 2) {
        throw std::invalid_argument("Snapshot must have 1 or 2 players");
    }
    for (const Json& entry : players) {
        Player player;
        player.id = Checked<int>(entry, "id");
        // 界面按席位查找角色，编号必须从 0 起连续且与数组顺序一致。
        if (player.id != static_cast<int>(snapshot.players.size())) {
            throw std::invalid_argument("Invalid or duplicate player id");
        }
        player.name = Checked<std::string>(entry, "name").substr(0, 24);
        player.position = {FiniteFloat(entry, "x", -100.0F, 2000.0F),
                           FiniteFloat(entry, "y", -100.0F, 1000.0F)};
        player.connected = Checked<bool>(entry, "connected");
        player.ready = Checked<bool>(entry, "ready");
        const int facing = Checked<int>(entry, "facing");
        if (facing < 0 || facing > static_cast<int>(Facing::Left)) {
            throw std::invalid_argument("Invalid player facing");
        }
        player.facing = static_cast<Facing>(facing);
        player.stamina = FiniteFloat(entry, "stamina", 0.f, kStaminaSeconds);
        player.exhausted = Checked<bool>(entry, "exhausted");
        if (!entry.at("held").is_null()) {
            player.held_item = ItemFromJson(entry.at("held"));
        }
        snapshot.players.push_back(std::move(player));
    }
    // 地图和碰撞盒由关卡定义决定，可变部分只有工位内容与加工时间。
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
        station.second = static_cast<Ingredient>(Checked<int>(entry, "second"));
        station.portions = Checked<int>(entry, "portions");
        station.elapsed = FiniteFloat(entry, "elapsed", 0.0F, 60.f);
        if (!entry.at("item").is_null()) {
            station.item = ItemFromJson(entry.at("item"));
        }
        if (!ValidBatch(station)) throw std::invalid_argument("Invalid station batch");
        snapshot.stations.push_back(std::move(station));
    }
    const Json& orders = value.at("orders");
    if (!orders.is_array() || orders.size() > static_cast<size_t>(definition.max_orders)) {
        throw std::invalid_argument("Invalid order collection");
    }
    // 同菜可以重复出现，订单号仍要唯一，保证提交一次只结算一张订单。
    std::set<uint64_t> seen_order_ids;
    for (const Json& entry : orders) {
        const uint64_t order_id = Checked<uint64_t>(entry, "id");
        if (order_id == 0 || order_id >= snapshot.next_customer || !seen_order_ids.insert(order_id).second) {
            throw std::invalid_argument("Invalid or duplicate order id");
        }
        snapshot.orders.push_back(
            {order_id, static_cast<RecipeId>(Checked<int>(entry, "recipe")),
             FiniteFloat(entry, "remaining", 0.0F, 900.0F),
             FiniteFloat(entry, "initial", 1.0F, 900.0F)});
        const auto& order = snapshot.orders.back();
        if (order.recipe != definition.Request(order_id))
            throw std::invalid_argument("Dish does not match the customer");
        const float budget = RecipeBook::Get(order.recipe).seconds;
        if (order.initial_seconds != budget || order.remaining_seconds <= 0 ||
            order.remaining_seconds > order.initial_seconds)
            throw std::invalid_argument("Invalid customer deadline");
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

// 此处校验动作名和输入范围。能否操作、是否重复、谁有权重开由房间和会话判定。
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
