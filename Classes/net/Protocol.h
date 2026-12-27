#ifndef STOVE_SQUAD_CLASSES_NET_PROTOCOL_H_
#define STOVE_SQUAD_CLASSES_NET_PROTOCOL_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/GameSession.h"
#include "json.hpp"

namespace kitchen {

using Json = nlohmann::json;

// 网络开销按字节限制，餐盘和事件数量则直接遵循规则层的上限。
constexpr std::size_t kMaxPacketBytes = 128 * 1024;
constexpr std::size_t kMaxFoodItems = kPlateCapacity;
constexpr std::size_t kMaxLogEntries = kEventHistoryLimit;
// 报文总长无法约束 JSON 的嵌套深度，解析前还需单独检查层数。
constexpr std::size_t kMaxJsonNestingDepth = 32;

// 客户端提交操作意图，玩家编号由服务器根据连接确定。
// 移动使用 x、y 与冲刺 flag，准备和暂停也使用 flag。sequence 在各自席位内递增。
struct Command {
  std::string type;
  uint64_t sequence{0};
  float x{0.0F};
  float y{0.0F};
  bool flag{false};
};

// 教学中的值对象示例。界面拿到某一版本的完整副本，不持有房间私有对象的指针。
// 同一份结构服务于本地绘制和伙伴端接收，渲染层无需知道数据来自哪一端。
struct GameSnapshot {
  uint64_t revision{0};
  LevelId level_id{LevelId::SunnyKitchen};
  // 本局自选的 1–4 道今日菜单。工位布局与顾客序列都由它推导或校验。
  std::vector<RecipeId> menu;
  Phase phase{Phase::Lobby};
  float remaining_seconds{0.0F};
  uint64_t next_customer{1};
  int revenue{0};
  int target_revenue{0};
  bool won{false};
  // 只同步本局进度，任务名称、指定菜谱和奖励由同版本关卡定义提供。
  bool mission_completed{false};
  std::vector<Player> players;
  std::vector<Station> stations;
  std::vector<Order> orders;
  std::vector<std::string> event_log;
};

// 第一层编解码只处理 JSON 正文。四字节长度前缀由 LanTransport 添加。
// 无效正文和结构会抛出异常，接收端在消息边界拦截，避免发布只解析了一半的对象。
std::string EncodeMessage(const Json& message);
Json DecodeMessage(const std::string& bytes);

// 第二层转换检查具体业务字段。SnapshotFromJson 的参数是消息中的 snapshot 字段。
Json ItemToJson(const Item& item);
Item ItemFromJson(const Json& value);
Json SnapshotToJson(const GameSession& session, uint64_t elapsed_ticks);
GameSnapshot SnapshotFromJson(const Json& value);

Json CommandToJson(const Command& command);
Command CommandFromJson(const Json& value);

}  // namespace kitchen

#endif  // STOVE_SQUAD_CLASSES_NET_PROTOCOL_H_
