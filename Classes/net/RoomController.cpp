#include "RoomController.h"

#include <random>
#include <sstream>

namespace kitchen {

namespace {

std::string MakeToken() {
    static std::mt19937_64 generator{std::random_device{}()};
    std::ostringstream output;
    output << std::hex << generator() << generator();
    return output.str();
}

RejectCode ValidateCommand(int player_id, bool owner) {
    if (player_id != 0 && player_id != 1) {
        return RejectCode::InvalidPlayer;
    }
    if (!owner && player_id != 1) {
        return RejectCode::InvalidPlayer;
    }
    return RejectCode::None;
}

}  // namespace

RoomController::RoomController(LevelId level_id, bool coop, bool anniversary)
    : session_(level_id, coop ? 2 : 1, anniversary), coop_(coop) {
    reconnect_tokens_[0] = MakeToken();
    reconnect_tokens_[1] = MakeToken();
    RefreshSnapshotCacheLocked();
}

JoinDecision RoomController::Join(const std::string& /*name*/, const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!coop_) {
        return {false, -1, "", "单人关卡没有联机席位"};
    }
    if (!token.empty()) {
        if (disconnect_deadline_ < 0.0F) {
            return {false, -1, "", "离线席位保留期已过，请让房主重开房间"};
        }
        for (int id = 1; id < 2; ++id) {
            if (reconnect_tokens_[static_cast<size_t>(id)] == token) {
                if (session_.players()[static_cast<size_t>(id)].connected) {
                    return {false, -1, "", "该席位仍在线，请先断开旧连接"};
                }
                UpdateConnectionLocked(id, true);
                return {true, id, token, "重连成功，已恢复当前关卡",
                        cached_replies_[static_cast<size_t>(id)].sequence};
            }
        }
        return {false, -1, "", "重连令牌无效；房主可重新开始房间"};
    }
    if (session_.players().size() < 2 || session_.players()[1].connected) {
        return {false, -1, "", "房间第二位玩家席位已占用"};
    }
    if (disconnect_deadline_ < 0.0F) {
        return {false, -1, "", "旧会话已结束，请让房主重新开始"};
    }
    disconnect_deadline_ = 0.0F;
    UpdateConnectionLocked(1, true);
    session_.SetReady(1, false);
    JoinDecision decision{true, 1, reconnect_tokens_[1], "加入房间成功，请准备",
                          cached_replies_[1].sequence};
    return decision;
}

void RoomController::UpdateConnectionLocked(int player_id, bool connected) {
    if (player_id <= 0 || player_id >= static_cast<int>(session_.players().size())) {
        return;
    }
    if (session_.phase() == Phase::Playing || session_.phase() == Phase::Paused) {
        if (!connected && session_.players()[static_cast<size_t>(player_id)].connected) {
            disconnect_deadline_ = kReconnectRetentionSeconds;
        } else if (connected) {
            disconnect_deadline_ = 0.0F;
        }
    }
    session_.SetConnected(player_id, connected);
    last_revision_ = UINT64_MAX;
}

void RoomController::MarkConnected(int player_id, bool connected) {
    std::lock_guard<std::mutex> lock(mutex_);
    UpdateConnectionLocked(player_id, connected);
}

ActionResult RoomController::Apply(int player_id, const Command& command) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (const RejectCode validation = ValidateCommand(player_id, true);
        validation != RejectCode::None) {
        return ActionResult::Reject(validation, "不能操作其他玩家的角色");
    }
    const size_t index = static_cast<size_t>(player_id);
    CachedReply& cached = cached_replies_[index];
    if (cached.sequence == command.sequence) {
        if (cached.command == CommandToJson(command)) {
            return cached.result;  // Retransmission: execute at most once.
        }
        return ActionResult::Reject(RejectCode::DuplicateRequest, "请求序号已被其他操作使用");
    }
    if (command.sequence < cached.sequence) {
        return ActionResult::Reject(RejectCode::DuplicateRequest, "旧请求已忽略");
    }
    ActionResult result;
    if (command.type == "move") {
        result = session_.SetDirection(player_id, command.x, command.y);
    } else if (command.type == "interact") {
        result = session_.Interact(player_id);
    } else if (command.type == "ready") {
        result = session_.SetReady(player_id, command.flag);
    } else if (command.type == "start") {
        result = session_.StartGame(player_id);
    } else if (command.type == "pause") {
        result = session_.SetPaused(player_id, command.flag);
    } else if (command.type == "restart") {
        if (player_id != 0) {
            result = ActionResult::Reject(RejectCode::InvalidPlayer, "只有房主可重开关卡");
        } else {
            const bool guest_connected = session_.players().size() > 1 && session_.players()[1].connected;
            session_.Reset();
            disconnect_deadline_ = 0.0F;
            if (guest_connected) {
                session_.SetConnected(1, true);
            }
            result = ActionResult::Ok("已恢复关卡初始状态，请双方重新准备");
        }
    } else if (command.type == "leave") {
        result = ActionResult::Ok("已离开房间");
    } else {
        result = ActionResult::Reject(RejectCode::BadMessage, "未知操作");
    }
    cached = {command.sequence, result, CommandToJson(command)};
    last_revision_ = UINT64_MAX;  // Also publish rejections/acks without extra game mutations.
    return result;
}

void RoomController::Tick(float elapsed_seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!std::isfinite(elapsed_seconds) || elapsed_seconds <= 0.0F) {
        return;
    }
    accumulator_ += std::min(elapsed_seconds, 0.25F);
    while (accumulator_ >= kFixedStep) {
        session_.Tick(kFixedStep);
        accumulator_ -= kFixedStep;
        ++elapsed_ticks_;
        if (disconnect_deadline_ > 0.0F) {
            disconnect_deadline_ = std::max(0.0F, disconnect_deadline_ - kFixedStep);
            if (disconnect_deadline_ == 0.0F) {
                disconnect_deadline_ = -1.0F;
                // UI retains the finished/reconnect-required state; no client may silently take over.
            }
        }
    }
    if (last_revision_ != session_.revision()) {
        RefreshSnapshotCacheLocked();
    }
}

void RoomController::RefreshSnapshotCacheLocked() const {
    cached_snapshot_ = SnapshotToJson(session_, elapsed_ticks_);
    cached_state_ = SnapshotFromJson(cached_snapshot_);
    last_revision_ = session_.revision();
}

uint64_t RoomController::Revision() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return session_.revision();
}

GameSnapshot RoomController::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    // The typed snapshot is rebuilt only when the authoritative revision
    // changes, so per-frame UI reads no longer pay a JSON round trip.
    if (last_revision_ != session_.revision()) {
        RefreshSnapshotCacheLocked();
    }
    return cached_state_;
}

Json RoomController::SnapshotMessage() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (last_revision_ != session_.revision()) {
        RefreshSnapshotCacheLocked();
    }
    return {{"protocol", kProtocolVersion}, {"type", "snapshot"}, {"snapshot", cached_snapshot_},
            {"reconnect_seconds", std::max(0.0F, disconnect_deadline_)}};
}

}  // namespace kitchen
