#ifndef STOVE_SQUAD_CLASSES_CORE_GAME_SESSION_H_
#define STOVE_SQUAD_CLASSES_CORE_GAME_SESSION_H_

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "core/KitchenMap.h"
#include "core/Recipe.h"

namespace kitchen {

// 玩家可以预期的失败通过返回值传递。调用者用枚举判断原因，用中文消息反馈给玩家。
struct ActionResult {
  bool accepted{false};
  RejectCode code{RejectCode::None};
  std::string message;

  static ActionResult Ok(std::string message = "操作成功");
  static ActionResult Reject(RejectCode code, std::string message);
};

// 一局厨房拥有自己的玩家、工位与订单。外部通过命令改变状态，通过只读接口生成快照。
// 单人和双人复用相同规则，联机同步与线程互斥由外层 RoomController 负责。
class GameSession {
 public:
  explicit GameSession(LevelId level_id, int player_count = 1,
                       const std::vector<RecipeId>& menu = {});

  // 重开回到大厅，保留关卡配置与单调增长的版本号。
  void Reset();

  // 只能在大厅改变准备状态。所有席位就绪、搭档在线后，房主才能开局。
  ActionResult SetReady(int player_id, bool ready);
  ActionResult StartGame(int requesting_player_id);
  ActionResult SetPaused(int requesting_player_id, bool paused);

  // 输入立即更新朝向，实际位移和冲刺耗能由下一次 Tick 计算。
  ActionResult SetDirection(int player_id, float x, float y,
                            bool sprint = false);
  void SetConnected(int player_id, bool connected);

  // 以规则层当前位置选择工位。点击寻路的终点只引导移动，不能远程取物。
  ActionResult Interact(int player_id);

  // 唯一推进游戏时间的入口，调用方正常按 kFixedStep 驱动。
  void Tick(float delta_seconds);

  // 引用只在会话有效且未修改相应数据时使用，跨线程展示时应读取房间快照。
  const KitchenLevel& level() const { return level_; }
  Phase phase() const { return phase_; }
  uint64_t next_customer() const { return next_order_id_; }
  int revenue() const { return revenue_; }
  bool mission_completed() const { return mission_completed_; }
  bool won() const { return revenue_ >= level_.target_revenue; }
  uint64_t revision() const { return revision_; }
  float remaining_seconds() const { return remaining_seconds_; }
  const std::vector<Player>& players() const { return players_; }
  const std::vector<Station>& stations() const { return stations_; }
  const std::deque<Order>& orders() const { return orders_; }
  const std::vector<std::string>& event_log() const { return event_log_; }

 private:
  bool IsWalkable(const Vec2& position) const;

  // Interact 完成阶段、玩家、距离的公共校验后，再分派给工位处理函数。
  ActionResult HandleIngredientSource(Player& player, const Station& station);
  ActionResult HandlePlateSource(Player& player);
  ActionResult HandleTrash(Player& player);
  ActionResult HandleProcessor(Player& player, Station& station);
  ActionResult HandleAssembly(Player& player, Station& station);
  ActionResult HandleServing(Player& player);
  void AdvanceStation(Station& station, float delta_seconds);
  void AddEvent(std::string event);
  ActionResult TakeOrder(const Player& player);

  KitchenLevel level_;
  Phase phase_{Phase::Lobby};
  int player_count_{1};
  int revenue_{0};
  bool mission_completed_{false};
  uint64_t revision_{0};
  float remaining_seconds_{0.0F};
  // 菜谱下标可以循环，订单编号在同一局内必须唯一。
  uint64_t next_order_id_{1};
  std::vector<Player> players_;
  std::vector<Station> stations_;
  std::deque<Order> orders_;
  std::vector<std::string> event_log_;
};

}  // namespace kitchen

#endif  // STOVE_SQUAD_CLASSES_CORE_GAME_SESSION_H_
