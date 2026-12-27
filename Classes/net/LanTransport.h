#ifndef STOVE_SQUAD_CLASSES_NET_LAN_TRANSPORT_H_
#define STOVE_SQUAD_CLASSES_NET_LAN_TRANSPORT_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "net/RoomController.h"

namespace kitchen {

// 传输层只负责 TCP 连接与消息边界，联机规则通过回调交给房间控制器。
// 场景持有该对象，启动和停止由场景线程串行调用。析构时 Stop 等待工作线程退出。
class LanTransport {
 public:
  // 主机用前三种回调处理伙伴操作。快照既可在工作线程入房时生成，也可由主线程广播。
  using JoinHandler =
      std::function<JoinDecision(const std::string&, const std::string&)>;
  using CommandHandler = std::function<Json(int, const Command&)>;
  using DisconnectHandler = std::function<void(int)>;
  using SnapshotProvider = std::function<Json()>;
  // 伙伴收到消息或网络出错时处于工作线程，回调只入队，交给 Cocos 主线程更新节点。
  using JsonHandler = std::function<void(const Json&)>;
  using ErrorHandler = std::function<void(const std::string&)>;

  LanTransport();
  ~LanTransport();

  bool StartHost(uint16_t port, JoinHandler on_join, CommandHandler on_command,
                 DisconnectHandler on_disconnect,
                 SnapshotProvider snapshot_provider, ErrorHandler on_error);
  void StartClient(const std::string& host, uint16_t port,
                   const std::string& token, const std::string& name,
                   JsonHandler on_message, ErrorHandler on_error);
  // 主线程将意图放入发送队列，无需等待 TCP 发送完成。
  void SendCommand(const Command& command);
  void BroadcastSnapshots();
  void Stop();
  bool running() const;
  // 测试传入端口 0，由系统分配空闲端口，随后从此处读取实际绑定值。
  uint16_t BoundPort() const;

 private:
  // PImpl 隐藏不同平台的套接字类型。unique_ptr 独占实现对象，防止复制同一组连接。
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kitchen

#endif  // STOVE_SQUAD_CLASSES_NET_LAN_TRANSPORT_H_
