#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "core/GameSession.h"
#include "net/LanTransport.h"

using namespace kitchen;

namespace {

int assertions = 0;

void Check(bool condition, const std::string& message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}

template <typename Function>
void CheckInvalid(Function function, const std::string& message) {
    bool raised = false;
    try {
        function();
    } catch (const std::exception&) {
        raised = true;
    }
    Check(raised, message);
}

void Advance(GameSession& session, float seconds) {
    const int steps = static_cast<int>(std::ceil(seconds / 0.025F));
    for (int i = 0; i < steps; ++i) session.Tick(seconds / static_cast<float>(steps));
}

void MoveTo(GameSession& session, float target_x, float target_y) {
    for (int step = 0; step < 3000; ++step) {
        const Vec2 start = session.players()[0].position;
        const float dx = target_x - start.x;
        const float dy = target_y - start.y;
        const float distance = std::sqrt(dx * dx + dy * dy);
        if (distance < 2.0F) {
            session.SetDirection(0, 0.0F, 0.0F);
            return;
        }
        session.SetDirection(0, dx / distance, dy / distance);
        session.Tick(std::min(0.025F, distance / kPlayerSpeed));
    }
    throw std::runtime_error("Navigation could not reach requested test waypoint");
}

void MoveTo(GameSession& session, const Vec2& waypoint) {
    MoveTo(session, waypoint.x, waypoint.y);
}

void MoveTo(GameSession& session, std::initializer_list<Vec2> waypoints) {
    for (const Vec2& waypoint : waypoints) MoveTo(session, waypoint.x, waypoint.y);
}

const Player& PlayerState(GameSession& session) { return session.players().at(0); }

void PreparePlate(GameSession& session) {
    MoveTo(session, {{390, 450}, {270, 450}, {270, 135}});
    const ActionResult plate_pick = session.Interact(0);
    Check(plate_pick.accepted, "Plate source failed: " + plate_pick.message +
          "; position " + std::to_string(PlayerState(session).position.x) + "," +
          std::to_string(PlayerState(session).position.y));
    MoveTo(session, {560, 135});
    Check(session.Interact(0).accepted, "Plate should be placeable on assembly station");
}

void FetchTomatoAndChop(GameSession& session) {
    MoveTo(session, {{390, 135}, {390, 450}, {110, 450}});
    Check(session.Interact(0).accepted, "Tomato source should give a tomato");
    MoveTo(session, {560, 450});
    Check(session.Interact(0).accepted, "Food should enter cutting board");
    Advance(session, 2.6F);
    Check(session.Interact(0).accepted, "Cut food should be taken from board");
    Check(PlayerState(session).held_item->chopped, "Cutting must change ingredient state");
}

void TestRecipesAndDelivery() {
    GameSession session(LevelId::SunnyKitchen, 1);
    Check(!session.Interact(0).accepted, "Lobby interaction must be rejected");
    Check(session.StartGame(0).accepted, "Single player starts without network");
    const size_t order_capacity = static_cast<size_t>(BuildLevel(LevelId::SunnyKitchen).max_orders);
    Check(session.orders().size() == order_capacity, "Multiple independent orders must be visible");
    PreparePlate(session);
    FetchTomatoAndChop(session);
    MoveTo(session, {780, 450});
    Check(session.Interact(0).accepted, "Chopped food should enter stove");
    Advance(session, 4.1F);
    Check(session.Interact(0).accepted, "Cooked food should be collected");
    Check(PlayerState(session).held_item->heat == HeatState::Cooked, "Heat should finish at 4 seconds");
    MoveTo(session, {{780, 200}, {560, 135}});
    const ActionResult combined = session.Interact(0);
    Check(combined.accepted, "Cooked ingredient should merge with plate");
    Check(RecipeBook::Matches(*PlayerState(session).held_item, RecipeId::TomatoSoup),
          "Plate should exactly match tomato soup");
    MoveTo(session, {800, 135});
    Check(session.Interact(0).accepted, "Tomato soup delivery should succeed");
    Check(session.score() == 100 && !PlayerState(session).held_item.has_value(),
          "Delivery awards exactly one order and releases held plate");
    Check(session.orders().size() == order_capacity && session.orders()[0].id == 2,
          "Only the matching order should be removed and a new one issued");

    const Item plate = [] {
        Item item = Item::Plate();
        item.foods.push_back(Item::Food(Ingredient::Tomato));
        return item;
    }();
    Check(!RecipeBook::Matches(plate, RecipeId::TomatoSoup), "Raw food cannot match prepared recipe");
    Check(!RecipeBook::Matches(plate, RecipeId::FriedChicken), "Wrong ingredient cannot match recipe");
    Check(!RecipeBook::Matches(plate, RecipeId::GardenVegetables), "Missing second ingredient cannot match");
    const std::vector<Recipe> recipes = RecipeBook::All();
    Check(recipes.size() == 3, "At least three required recipes should exist");
    Check(recipes[2].required_foods.size() == 2, "Garden dish must combine two ingredients");
}

void TestHandsProcessingBurnAndRestart() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    MoveTo(session, {110, 450});
    session.Interact(0);
    const Item original = *PlayerState(session).held_item;
    const int score = session.score();
    Check(session.Interact(0).code == RejectCode::HandsFull, "Cannot hold two ingredients");
    Check(PlayerState(session).held_item->ingredient == original.ingredient && session.score() == score,
          "Rejected command cannot mutate hand or score");
    MoveTo(session, {780, 450});
    Check(session.Interact(0).code == RejectCode::NotReady, "Heating must require prior chopping");
    Check(PlayerState(session).held_item.has_value(), "Invalid stove operation cannot consume food");
    MoveTo(session, {560, 450});
    session.Interact(0);
    Advance(session, 2.6F);
    session.Interact(0);
    MoveTo(session, {780, 450});
    session.Interact(0);
    Advance(session, 3.0F);
    session.SetPaused(0, true);
    const float level_time = session.remaining_seconds();
    const float order_time = session.orders().at(0).remaining_seconds;
    const float processing_time = session.stations().at(5).elapsed;
    const Vec2 position = PlayerState(session).position;
    session.Tick(20.0F);
    Check(session.remaining_seconds() == level_time && session.orders().at(0).remaining_seconds == order_time,
          "Pause must freeze level and order timers");
    Check(session.stations().at(5).elapsed == processing_time && PlayerState(session).position.x == position.x,
          "Pause must freeze processing and player position");
    Check(!session.Interact(0).accepted && !session.SetDirection(0, 1, 0).accepted,
          "Pause must reject gameplay actions without side effects");
    session.SetPaused(0, false);
    Advance(session, 9.1F);
    session.Interact(0);
    Check(PlayerState(session).held_item->IsBurnt(), "Food left after cooking must burn");
    MoveTo(session, {800, 135});
    Check(!session.Interact(0).accepted && session.score() == 0, "Burnt food can never score");
    MoveTo(session, {1030, 135});
    Check(session.Interact(0).accepted && !PlayerState(session).held_item.has_value(),
          "Trash must clear burnt items");
    session.SetPaused(0, true);
    session.StartGame(0);
    Check(session.phase() == Phase::Paused, "Game cannot be silently restarted as if it began");
    session.SetPaused(0, false);
    Advance(session, 180.0F);
    Check(session.phase() == Phase::Finished && !session.won(), "Level must finish with pass/fail result");
}

void TestCollisionsAndInvalidInput() {
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    MoveTo(session, {560, 450});
    session.SetDirection(0, 0.0F, 1.0F);
    Advance(session, 1.0F);
    Check(PlayerState(session).position.y <= 462.01F, "Station collision must block crossing");
    MoveTo(session, {390, 450});
    MoveTo(session, {560, 390});
    session.SetDirection(0, 0.0F, -1.0F);
    Advance(session, 1.0F);
    Check(PlayerState(session).position.y >= 345.9F, "Wall collision must block crossing");
    session.SetDirection(0, std::numeric_limits<float>::quiet_NaN(),
                       std::numeric_limits<float>::infinity());
    session.SetDirection(0, 100.0F, 100.0F);
    Advance(session, 0.1F);
    Check(std::isfinite(PlayerState(session).position.x) && std::isfinite(PlayerState(session).position.y),
          "Non-finite and oversized input cannot produce corrupt position");
    Check(!session.Interact(99).accepted, "Invalid player ID must be rejected");
    session.Reset();
    Check(session.score() == 0 && session.orders().empty() && session.phase() == Phase::Lobby,
          "Restart must reset score, orders and phase");
    Check(session.stations().size() == BuildLevel(LevelId::SunnyKitchen).stations.size(),
          "Restart must restore every workstation");
}

void TestProtocolAndRoomConcurrency() {
    GameSession session(LevelId::IslandKitchen, 1);
    session.StartGame(0);
    session.Tick(0.1F);
    const GameSnapshot snapshot = SnapshotFromJson(SnapshotToJson(session, 4));
    Check(snapshot.level_id == LevelId::IslandKitchen && snapshot.players.size() == 1,
          "Snapshot round-trip preserves level and players");
    Check(snapshot.stations.size() == BuildLevel(LevelId::IslandKitchen).stations.size(),
          "Snapshot preserves distinct second-map station layout");
    CheckInvalid([] { DecodeMessage("{broken"); }, "Malformed JSON must be rejected");
    CheckInvalid([] { DecodeMessage("[]"); }, "Non-object packet must be rejected");
    CheckInvalid([] { DecodeMessage("{\"protocol\":999,\"type\":\"join\"}"); },
                 "Unknown protocol must be rejected");
    Json too_large = {{"type", "join"}, {"data", std::string(kMaxPacketBytes + 1, 'x')}};
    CheckInvalid([&] { EncodeMessage(too_large); }, "Oversized packet must be rejected");
    const std::string deep = "{\"type\":\"join\",\"data\":" +
        std::string(kMaxJsonNestingDepth + 1, '[') +
        std::string(kMaxJsonNestingDepth + 1, ']') + "}";
    CheckInvalid([&] { DecodeMessage(deep); },
                 "Excessively nested JSON must be rejected instead of exhausting the stack");
    Json brackets = {{"type", "join"}, {"name", std::string(200, '[')}};
    const Json parsed_brackets = DecodeMessage(EncodeMessage(brackets));
    Check(parsed_brackets.at("name") == brackets.at("name"),
          "Brackets inside JSON strings must not count toward nesting depth");
    Json command = CommandToJson({"interact", 1, 0, 0, false});
    command["x"] = std::numeric_limits<float>::quiet_NaN();
    CheckInvalid([&] { CommandFromJson(command); }, "NaN input must be rejected by finite-number checks");

    // Snapshot hardening: the UI derives roles, hit boxes and timers from the
    // host snapshot, so a tampered or corrupted payload must never slip through.
    const Json baseline = SnapshotToJson(session, 4);
    Json duplicated_players = baseline;
    duplicated_players["players"][0]["id"] = 1;
    CheckInvalid([&] { SnapshotFromJson(duplicated_players); },
                 "Snapshot must reject duplicate player ids");
    Json oversized_box = baseline;
    oversized_box["stations"][0]["hx"] = 999.0F;
    CheckInvalid([&] { SnapshotFromJson(oversized_box); },
                 "Snapshot must reject tampered station hit box");
    Check(!baseline["orders"].empty() && baseline["orders"][0]["initial"].get<float>() > 0.0F,
          "Playing snapshot must carry timed orders");
    Json reversed_timer = baseline;
    reversed_timer["orders"][0]["remaining"] = 500.0F;
    CheckInvalid([&] { SnapshotFromJson(reversed_timer); },
                 "Snapshot must reject an order whose remaining time exceeds its initial time");
    Json negative_score = baseline;
    negative_score["score"] = -1;
    CheckInvalid([&] { SnapshotFromJson(negative_score); },
                 "Snapshot must reject a negative score");
    Json zero_order_id = baseline;
    zero_order_id["orders"][0]["id"] = 0;
    CheckInvalid([&] { SnapshotFromJson(zero_order_id); },
                 "Snapshot must reject a zero order id");
    Json duplicate_order_ids = baseline;
    duplicate_order_ids["orders"][0]["id"] = 77;
    duplicate_order_ids["orders"][1]["id"] = 77;
    CheckInvalid([&] { SnapshotFromJson(duplicate_order_ids); },
                 "Snapshot must reject duplicate order ids");
    Json forged_target = baseline;
    forged_target["target"] = 1;
    CheckInvalid([&] { SnapshotFromJson(forged_target); },
                 "Snapshot must reject a tampered target score");
    Json won_without_score = baseline;
    won_without_score["won"] = true;
    CheckInvalid([&] { SnapshotFromJson(won_without_score); },
                 "Snapshot must reject a won flag that contradicts the score");
    Json overlong_remaining = baseline;
    overlong_remaining["remaining"] = 999.0F;
    CheckInvalid([&] { SnapshotFromJson(overlong_remaining); },
                 "Snapshot must reject remaining time above the level duration");

    RoomController room(LevelId::SunnyKitchen, true);
    const JoinDecision guest = room.Join("伙伴", "");
    Check(guest.accepted, "A guest should join LAN room");
    Check(guest.last_sequence == 0, "A brand new guest starts with no consumed sequence");
    Check(!room.Join("伙伴", guest.token).accepted, "Connected token must reject duplicate sessions");
    Check(!room.Join("第二台", "").accepted, "Room must reject third concurrent player");
    Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted, "Host must ready");
    Check(room.Apply(1, {"ready", 2, 0, 0, true}).accepted, "Guest must ready");
    Check(room.Apply(0, {"ready", 1, 0, 0, true}).accepted, "Retransmitted ready is harmless");
    Check(!room.Apply(1, {"start", 3, 0, 0, false}).accepted, "Guest cannot force start");
    Check(room.Apply(0, {"start", 3, 0, 0, false}).accepted, "Both-ready room starts");

    std::atomic<bool> failed{false};
    std::vector<std::thread> workers;
    for (int worker = 0; worker < 3; ++worker) {
        workers.emplace_back([&, worker] {
            try {
                for (int index = 0; index < 180; ++index) {
                    if (worker == 0) {
                        room.Tick(1.0F / 60.0F);
                    } else {
                        room.Apply(worker, {"move", static_cast<uint64_t>(10 + index),
                                            0.2F, 0.1F, false});
                        const auto state = room.SnapshotMessage();
                        if (state["type"] != "snapshot") throw std::runtime_error("Invalid concurrent snapshot");
                    }
                }
            } catch (...) {
                failed = true;
            }
        });
    }
    for (auto& worker : workers) worker.join();
    Check(!failed && room.Snapshot().phase == Phase::Playing, "Concurrent commands and snapshots are safe");
    const uint64_t restart_before = room.Snapshot().revision;
    Check(room.Apply(0, {"restart", 4, 0, 0, false}).accepted, "Host must be able to restart from playing");
    const GameSnapshot restarted = room.Snapshot();
    Check(restarted.phase == Phase::Lobby && restarted.revision > restart_before,
          "Restart must publish a strictly newer revision so peers accept it");
    Check(restarted.players[1].connected, "A connected guest must keep its seat after restart");
    // Re-lobby flow: both players ready up again and the host starts a new round.
    // Sequences continue above the ones used by the concurrency workers.
    Check(room.Apply(0, {"ready", 1000, 0, 0, true}).accepted, "Host must ready again after restart");
    Check(room.Apply(1, {"ready", 1001, 0, 0, true}).accepted, "Guest must ready again after restart");
    Check(room.Apply(0, {"start", 1002, 0, 0, false}).accepted, "Room must start again after restart");
    Check(room.Snapshot().phase == Phase::Playing, "Restarted room must be playable again");
    room.MarkConnected(1, false);
    const GameSnapshot disconnected = room.Snapshot();
    Check(!disconnected.players[1].connected && disconnected.stations.size() > 0,
          "Disconnect state must be part of authoritative snapshot");
    Check(room.Join("伙伴", guest.token).accepted, "Token must restore an offline seat");
    const JoinDecision resumed = room.Join("伙伴", guest.token);
    Check(!resumed.accepted, "A restored seat cannot be joined twice while still connected");
    room.MarkConnected(1, false);
    const JoinDecision restored = room.Join("伙伴", guest.token);
    Check(restored.accepted && restored.last_sequence == 1001,
          "Reconnect must report the seat's last consumed sequence so new commands are accepted");
    Check(room.Apply(1, {"move", 1003, 0.1F, 0.1F, false}).accepted,
          "Commands after reconnect must continue above the reported sequence");
    room.MarkConnected(1, false);
    for (int elapsed = 0; elapsed < 236; ++elapsed) room.Tick(0.25F);
    Check(room.Join("伙伴", guest.token).accepted,
          "Token must still restore the seat just before the 60 s retention period ends");
    room.MarkConnected(1, false);
    for (int elapsed = 0; elapsed < 260; ++elapsed) room.Tick(0.25F);
    Check(!room.Join("伙伴", guest.token).accepted, "Token must expire after reconnect retention period");
}

void TestOrderSequenceCycles() {
    const KitchenLevel level = BuildLevel(LevelId::SunnyKitchen);
    GameSession session(LevelId::SunnyKitchen, 1);
    session.StartGame(0);
    const size_t capacity = static_cast<size_t>(level.max_orders);
    for (int round = 0; round < 2; ++round) {
        Advance(session, level.order_seconds + 1.0F);
        Check(session.orders().size() == capacity, "Expired orders must be replenished from cycled sequence");
    }
    const uint64_t newest = session.orders().back().id;
    Check(newest > level.order_sequence.size(),
          "Order sequence must cycle so a long level never runs out of orders");
    Check(session.phase() == Phase::Playing, "Order expiry must not end the level early");
}

void TestLanTransport() {
    RoomController room(LevelId::SunnyKitchen, true);
    LanTransport host;
    std::mutex errors_mutex;
    std::string error;
    auto report = [&](const std::string& text) {
        std::lock_guard<std::mutex> lock(errors_mutex);
        error = text;
    };
    const bool started = host.StartHost(
        0,  // Ask the OS for a free loopback port so parallel CI runs do not collide.
        [&](const std::string& name, const std::string& token) { return room.Join(name, token); },
        [&](int id, const Command& command) {
            const ActionResult result = room.Apply(id, command);
            return Json{{"protocol", kProtocolVersion}, {"type", "ack"}, {"accepted", result.accepted},
                        {"message", result.message}, {"sequence", command.sequence}};
        },
        [&](int id) { room.MarkConnected(id, false); },
        [&] { return room.SnapshotMessage(); }, report);
    const uint16_t port = host.BoundPort();
    Check(started && port != 0, "Loopback host should bind an ephemeral LAN test port");
    LanTransport client;
    std::mutex messages_mutex;
    std::vector<Json> messages;
    client.StartClient("127.0.0.1", port, "", "测试伙伴",
                       [&](const Json& value) {
                           std::lock_guard<std::mutex> lock(messages_mutex);
                           messages.push_back(value);
                       }, report);
    bool joined = false;
    std::string token;
    for (int wait = 0; wait < 200 && !joined; ++wait) {
        host.BroadcastSnapshots();
        {
            std::lock_guard<std::mutex> lock(messages_mutex);
            for (const Json& value : messages) {
                if (value.value("type", "") == "join_ok") {
                    joined = true;
                    token = value.at("token").get<std::string>();
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Check(joined && !token.empty(), "TCP client must join and receive reconnect token");
    client.SendCommand({"ready", 1, 0, 0, true});
    bool acknowledged = false;
    for (int wait = 0; wait < 200 && !acknowledged; ++wait) {
        // Sleep outside the lock: the network thread needs messages_mutex to
        // deliver the acknowledgement we are waiting for.
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        std::lock_guard<std::mutex> lock(messages_mutex);
        for (const Json& value : messages) {
            acknowledged = acknowledged || (value.value("type", "") == "ack" &&
                                            value.value("accepted", false));
        }
    }
    Check(acknowledged, "LAN command must receive an authoritative acknowledgement");
    client.Stop();
    // The protocol rejects a token while the old seat is still marked online,
    // so wait until the host has observed the disconnect before reconnecting.
    bool host_saw_disconnect = false;
    for (int wait = 0; wait < 200 && !host_saw_disconnect; ++wait) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const GameSnapshot state = room.Snapshot();
        host_saw_disconnect = state.players.size() > 1 && !state.players[1].connected;
    }
    Check(host_saw_disconnect, "Host must observe the dropped client before a token reconnect");
    LanTransport reconnected;
    std::atomic<bool> restored{false};
    reconnected.StartClient("127.0.0.1", port, token, "测试伙伴",
                            [&](const Json& value) {
                                if (value.value("type", "") == "join_ok") restored = true;
                            }, report);
    for (int wait = 0; wait < 200 && !restored.load(); ++wait) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Check(restored.load(), "A disconnected client must rejoin using saved token");
    reconnected.Stop();
    host.Stop();
}

}  // namespace

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"Recipes and complete delivery", TestRecipesAndDelivery},
        {"Hands, processing, pause, burn and finish", TestHandsProcessingBurnAndRestart},
        {"Collisions and invalid input", TestCollisionsAndInvalidInput},
        {"Order sequence cycling", TestOrderSequenceCycles},
        {"Protocol and concurrency", TestProtocolAndRoomConcurrency},
        {"Loopback LAN and reconnect", TestLanTransport},
    };
    try {
        for (const auto& [name, test] : tests) {
            test();
            std::cout << "[PASS] " << name << '\n';
        }
        std::cout << assertions << " assertions passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
