#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "net/RoomController.h"

namespace kitchen {

// Length-prefixed UTF-8 JSON over TCP. Non-blocking sockets are confined to this worker.
class LanTransport {
public:
    using JoinHandler = std::function<JoinDecision(const std::string&, const std::string&)>;
    using CommandHandler = std::function<Json(int, const Command&)>;
    using DisconnectHandler = std::function<void(int)>;
    using SnapshotProvider = std::function<Json()>;
    using JsonHandler = std::function<void(const Json&)>;
    using ErrorHandler = std::function<void(const std::string&)>;

    LanTransport();
    ~LanTransport();

    bool StartHost(uint16_t port, JoinHandler on_join, CommandHandler on_command,
                   DisconnectHandler on_disconnect, SnapshotProvider snapshot_provider,
                   ErrorHandler on_error);
    void StartClient(const std::string& host, uint16_t port, const std::string& token,
                     const std::string& name, JsonHandler on_message, ErrorHandler on_error);
    void SendCommand(const Command& command);
    void BroadcastSnapshots();
    void Stop();
    bool running() const;
    // Actual TCP port bound by StartHost; useful when port 0 asks the OS for
    // an ephemeral port (for example in tests running in parallel).
    uint16_t BoundPort() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace kitchen
