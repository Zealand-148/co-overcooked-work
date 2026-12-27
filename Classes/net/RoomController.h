#ifndef STOVE_SQUAD_CLASSES_NET_ROOM_CONTROLLER_H_
#define STOVE_SQUAD_CLASSES_NET_ROOM_CONTROLLER_H_

#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "net/Protocol.h"

namespace kitchen {

// 入房结果按值交给传输层。只有通过校验时才返回席位及该席位的重连凭据。
struct JoinDecision {
  bool accepted{false};
  int player_id{-1};
  std::string token;
  std::string message;
  // 记录此席位已消费的最大序号。客户端重建后从下一号继续，避免误判为旧操作。
  uint64_t last_sequence{0};
};

// 房主与单人模式共用的房间。用组合持有唯一权威 GameSession，避免 UI 和网络各算一份营业额。
// Cocos 主线程推进时钟，网络线程处理伙伴请求。对外方法在同一把锁下访问会话，
// 只按值返回快照，调用方无需持锁绘制或发送，也不会保存失效的内部引用。
class RoomController {
 public:
  // menu 为空沿用该校区完整菜单；非空时是 1–4 道自选今日菜单。
  RoomController(LevelId level_id, bool coop,
                 const std::vector<RecipeId>& menu = {});

  // 首次入房传空令牌，重连传上次成功入房的令牌。保留期内只有原搭档能恢复席位。
  JoinDecision Join(const std::string& name, const std::string& token);
  void MarkConnected(int player_id, bool connected);

  // 每个席位的序号独立递增。重发最近一次相同命令会得到原回执，旧序号会被拒绝。
  ActionResult Apply(int player_id, const Command& command);
  void Tick(float elapsed_seconds);
  uint64_t Revision() const;
  GameSnapshot Snapshot() const;
  Json SnapshotMessage() const;

 private:
  // 两个席位独立去重。比对完整命令才能区分重发和误用同一序号的不同操作。
  struct CachedReply {
    uint64_t sequence{0};
    ActionResult result;
    Json command;
  };
  // Locked 后缀表示调用者已持有 mutex_（或处于尚未发布的构造期），内部不重复加锁。
  void UpdateConnectionLocked(int player_id, bool connected);
  // 同一版本同时生成网络 JSON 与界面用的强类型快照，确保两端观察同一份状态。
  void RefreshSnapshotCacheLocked() const;
  GameSession session_;
  bool coop_{false};
  std::array<CachedReply, 2> cached_replies_;
  uint64_t elapsed_ticks_{0};
  float accumulator_{0.0F};
  // 房主固定占用 0 号位，仅远端伙伴需要重连令牌。
  std::string guest_token_;
  // 正值为离线保留剩余秒数，0 表示未计时，负值表示已过期、等待房主重开。
  float disconnect_deadline_{0.0F};
  // mutable 允许只读查询加锁和更新缓存，不允许它们改变 session_ 的游戏规则状态。
  mutable uint64_t last_revision_{UINT64_MAX};
  mutable std::mutex mutex_;
  mutable Json cached_snapshot_;
  mutable GameSnapshot cached_state_;
};

}  // namespace kitchen

#endif  // STOVE_SQUAD_CLASSES_NET_ROOM_CONTROLLER_H_
