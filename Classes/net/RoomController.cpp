#include "RoomController.h"

#include <random>
#include <sstream>

namespace kitchen {

namespace {

std::string MakeToken() {
    // 不同房间可以在不同线程建连，避免跨房间并发改写同一个随机数引擎。
    static thread_local std::mt19937_64 generator{std::random_device{}()};
    std::ostringstream output;
    output << std::hex << generator() << generator();
    return output.str();
}

}  // namespace

RoomController::RoomController(LevelId level_id, bool coop, const std::vector<RecipeId>& menu)
    : session_(level_id, coop ? 2 : 1, menu), coop_(coop) {
    // 单人也走房间控制器，保证移动、工位和计时只有一套实现。
    RefreshSnapshotCacheLocked();
}

JoinDecision RoomController::Join(const std::string& /*name*/, const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!coop_) {
        return {false, -1, "", "单人关卡没有联机席位"};
    }
    // 联机房间总有两个席位。令牌只恢复旧伙伴，不在线也不代表席位可以被别人接管。
    if (disconnect_deadline_ < 0.0F) {
        return {false, -1, "", "离线席位保留期已过，请让房主重开关卡"};
    }
    if (session_.players()[1].connected) {
        return {false, -1, "", "伙伴席位仍在线，请先断开旧连接"};
    }
    if (!token.empty()) {
        if (token != guest_token_) {
            return {false, -1, "", "重连令牌无效，请核对房间或重新加入"};
        }
        UpdateConnectionLocked(1, true);
        return {true, 1, token, "重连成功，已恢复当前关卡", cached_replies_[1].sequence};
    }
    if (disconnect_deadline_ > 0.0F) {
        return {false, -1, "", "席位已为断线伙伴保留，请使用原令牌恢复"};
    }

    // 新伙伴领取新令牌，防止上一位伙伴随后凭老令牌恢复同一席位。
    guest_token_ = MakeToken();
    UpdateConnectionLocked(1, true);
    session_.SetReady(1, false);
    return {true, 1, guest_token_, "加入房间成功，请准备", cached_replies_[1].sequence};
}

void RoomController::UpdateConnectionLocked(int player_id, bool connected) {
    if (player_id <= 0 || player_id >= static_cast<int>(session_.players().size())) {
        return;
    }
    // 仅从在线切换为离线时启动一次计时，重复的断线回调不能延长保留期。
    if (connected) {
        disconnect_deadline_ = 0.0F;
    } else if ((session_.phase() == Phase::Playing || session_.phase() == Phase::Paused) &&
               session_.players()[static_cast<size_t>(player_id)].connected) {
        disconnect_deadline_ = kReconnectRetentionSeconds;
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
    // player_id 来自已绑定的连接或本地房主。单人房间根本没有 1 号席位。
    if (player_id < 0 || player_id >= static_cast<int>(session_.players().size()) ||
        !session_.players()[static_cast<size_t>(player_id)].connected) {
        return ActionResult::Reject(RejectCode::InvalidPlayer, "玩家席位不存在或已离线");
    }
    const size_t index = static_cast<size_t>(player_id);
    CachedReply& cached = cached_replies_[index];
    if (cached.sequence == command.sequence) {
        if (cached.command == CommandToJson(command)) {
            return cached.result;  // 重发沿用上次结果，尤其不能重复交餐、重复收款。
        }
        return ActionResult::Reject(RejectCode::DuplicateRequest, "请求序号已被其他操作使用");
    }
    if (command.sequence < cached.sequence) {
        return ActionResult::Reject(RejectCode::DuplicateRequest, "旧请求已忽略");
    }
    // 房间只负责路由、权限与去重，具体操作能否执行交由 GameSession 决定。
    ActionResult result;
    if (command.type == "move") {
        result = session_.SetDirection(player_id, command.x, command.y, command.flag);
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
            } else {
                guest_token_.clear();  // 重开不应让已过期的离线凭据重新生效。
            }
            result = ActionResult::Ok(coop_ ? "已恢复关卡初始状态，请双方重新准备" : "已重置关卡");
        }
    } else if (command.type == "leave") {
        result = ActionResult::Ok("已离开房间");
    } else {
        result = ActionResult::Reject(RejectCode::BadMessage, "未知操作");
    }
    cached = {command.sequence, result, CommandToJson(command)};
    // 回执单独发送。只有可见状态变化才更新版本，拒绝或仅改变方向无需强制重建快照。
    return result;
}

void RoomController::Tick(float elapsed_seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!std::isfinite(elapsed_seconds) || elapsed_seconds <= 0.0F) {
        return;
    }
    // 将不稳定的帧间隔累加为固定步长，不足一步留到下一帧。单帧最多补算 0.25 秒。
    accumulator_ += std::min(elapsed_seconds, 0.25F);
    while (accumulator_ >= kFixedStep) {
        session_.Tick(kFixedStep);
        accumulator_ -= kFixedStep;
        ++elapsed_ticks_;
        // 暂停会冻结 GameSession 内的关卡时钟，房间仍需处理掉线席位的超时。
        if (disconnect_deadline_ > 0.0F) {
            disconnect_deadline_ = std::max(0.0F, disconnect_deadline_ - kFixedStep);
            if (disconnect_deadline_ == 0.0F) {
                disconnect_deadline_ = -1.0F;
                guest_token_.clear();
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
    // 命令可能在两帧之间到达。读取前再检查版本，既不会返回旧值，也无需每次解析 JSON。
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
    // 断线计时在会话之外变化，不能连同快照一起按 revision 缓存。
    return {{"protocol", kProtocolVersion}, {"type", "snapshot"}, {"snapshot", cached_snapshot_},
            {"reconnect_seconds", std::max(0.0F, disconnect_deadline_)}};
}

}  // namespace kitchen
