#include "LanTransport.h"

#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <map>
#include <stdexcept>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kInvalidSocket = -1;
#endif

namespace kitchen {

namespace {

constexpr size_t kMaxOutboundBytes = 4 * kMaxPacketBytes;

// Wi-Fi 失去信号时 TCP 可能很久都收不到关闭事件。连续多个心跳周期没有任何消息才断线。
using Clock = std::chrono::steady_clock;
constexpr auto kPingInterval = std::chrono::seconds(3);
constexpr auto kIdleTimeout = kPingInterval * 4;

void CloseSocket(SocketHandle socket) {
    if (socket == kInvalidSocket) {
        return;
    }
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

// 非阻塞套接字暂时没有数据或写不下，保留缓冲区到下一轮继续处理。
bool WouldBlock() {
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

bool SetNonBlocking(SocketHandle socket) {
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(socket, FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(socket, F_GETFL, 0);
    return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

// 把连接超时拆成短等待。玩家在连接期间返回菜单，Stop 不必等到整个超时结束。
bool WaitWritable(SocketHandle socket, int timeout_ms, const std::atomic<bool>& running) {
    while (running && timeout_ms > 0) {
        fd_set write_set;
        fd_set error_set;
        FD_ZERO(&write_set);
        FD_ZERO(&error_set);
        FD_SET(socket, &write_set);
        FD_SET(socket, &error_set);
        const int slice = std::min(timeout_ms, 50);
        timeval timeout{0, slice * 1000};
#ifdef _WIN32
        const int ready = select(0, nullptr, &write_set, &error_set, &timeout);
#else
        const int ready = select(socket + 1, nullptr, &write_set, &error_set, &timeout);
#endif
        if (ready != 0) return ready > 0 && !FD_ISSET(socket, &error_set);
        timeout_ms -= slice;
    }
    return false;
}

bool ConnectWithTimeout(SocketHandle socket, const sockaddr_storage& address, socklen_t length,
                        int timeout_ms, const std::atomic<bool>& running) {
    if (!SetNonBlocking(socket)) {
        return false;
    }
    const int result = connect(socket, reinterpret_cast<const sockaddr*>(&address), length);
    if (result != 0 && !WouldBlock()) {
#ifdef _WIN32
        if (WSAGetLastError() != WSAEINPROGRESS) return false;
#else
        if (errno != EINPROGRESS) return false;
#endif
    }
    if (result != 0 && !WaitWritable(socket, timeout_ms, running)) {
        return false;
    }
    // 可写仅表示连接尝试结束，SO_ERROR 才能确定是否成功。
    int error = 0;
    socklen_t error_size = static_cast<socklen_t>(sizeof(error));
    return getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &error_size) == 0 &&
           error == 0;
}

// TCP 是字节流。发送时在每段 UTF-8 正文前写入四字节网络序长度，接收时按同一约定拆帧。
void AppendPayload(const std::string& payload, std::string* output) {
    const uint32_t length = htonl(static_cast<uint32_t>(payload.size()));
    const size_t old_size = output->size();
    output->resize(old_size + sizeof(length) + payload.size());
    std::memcpy(output->data() + old_size, &length, sizeof(length));
    std::memcpy(output->data() + old_size + sizeof(length), payload.data(), payload.size());
}

void AppendFrame(const Json& value, std::string* output) {
    AppendPayload(EncodeMessage(value), output);
}

// 每条连接独占一个缓冲区。一次 recv 可能只拿到半个包，也可能一次拿到多个完整包。
class PacketBuffer {
public:
    std::deque<Json> Take(const char* bytes, size_t size) {
        // 本次读取可能跨过最大帧的末尾。分帧后按各自长度检查，不合并计算两帧的上限。
        if (size > kMaxPacketBytes) {
            throw std::invalid_argument("Input frame exceeds memory limit");
        }
        buffer_.append(bytes, size);
        std::deque<Json> messages;
        while (buffer_.size() >= 4) {
            uint32_t network_length = 0;
            std::memcpy(&network_length, buffer_.data(), 4);
            const uint32_t length = ntohl(network_length);
            if (length == 0 || length > kMaxPacketBytes) {
                throw std::invalid_argument("Invalid frame length");
            }
            if (buffer_.size() < length + 4) {
                break;
            }
            messages.push_back(DecodeMessage(buffer_.substr(4, length)));
            buffer_.erase(0, length + 4);
        }
        return messages;
    }

private:
    std::string buffer_;
};

// joined 区分已连接和已入房。goodbye 表示拒绝入房，发完原因再关闭该连接。
struct Peer {
    SocketHandle socket{kInvalidSocket};
    int player_id{1};
    bool joined{false};
    bool goodbye{false};
    std::string outbound;
    PacketBuffer inbound;
    std::array<char, 4096> receive_bytes{};
    Clock::time_point last_received{Clock::now()};
};

// RAII 封装 Windows 网络库的成对初始化与清理，其他平台直接使用系统套接字。
struct SocketEnvironment {
    SocketEnvironment() {
#ifdef _WIN32
        WSADATA data{};
        ready = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#endif
    }
    ~SocketEnvironment() {
#ifdef _WIN32
        if (ready) WSACleanup();
#endif
    }
#ifdef _WIN32
    bool ready{false};
#else
    bool ready{true};
#endif
};

}  // namespace

// 网络线程负责收发和连接管理。running 仅用于通知退出，不能替代容器所需的互斥锁。
struct LanTransport::Impl {
    std::atomic<bool> running{false};
    std::thread worker;
    SocketHandle listen_socket{kInvalidSocket};
    SocketHandle client_socket{kInvalidSocket};
    uint16_t bound_port{0};
    std::map<SocketHandle, Peer> peers;
    std::deque<Command> pending_commands;
    // 房主模式保护 peers 和各自的待发内容，伙伴模式保护主线程写入的 pending_commands。
    std::mutex command_mutex;
    JoinHandler on_join;
    CommandHandler on_command;
    DisconnectHandler on_disconnect;
    SnapshotProvider snapshot_provider;
    JsonHandler on_message;
    ErrorHandler on_error;

    void NotifyError(const std::string& message) {
        if (on_error) on_error(message);
    }

    // send 可能只发送一部分，必须保留未发送的后缀，否则下一帧的长度头会错位。
    void Flush(Peer* peer) {
        std::array<char, 4096> scratch{};
        while (!peer->outbound.empty()) {
            const size_t length = std::min(peer->outbound.size(), scratch.size());
            std::memcpy(scratch.data(), peer->outbound.data(), length);
#ifdef _WIN32
            const int sent = send(peer->socket, scratch.data(), static_cast<int>(length), 0);
#else
            const int sent = static_cast<int>(send(peer->socket, scratch.data(), length, MSG_NOSIGNAL));
#endif
            if (sent > 0) {
                peer->outbound.erase(0, static_cast<size_t>(sent));
                if (peer->goodbye && peer->outbound.empty()) return;
            } else if (sent < 0 && WouldBlock()) {
                return;
            } else {
                throw std::runtime_error("Client connection lost");
            }
        }
    }

    void ProcessClientPacket(const Json& message, Peer* peer) {
        // 首包必须是 join，房间同意后将连接绑定到玩家编号，后续操作复用这个编号。
        if (!peer->joined) {
            if (message.at("type") != "join") {
                throw std::invalid_argument("Join must be the first message");
            }
            const std::string token = message.value("token", "");
            const std::string name = message.value("name", "伙伴").substr(0, 24);
            JoinDecision decision = on_join ? on_join(name, token)
                                            : JoinDecision{false, -1, "", "Host unavailable"};
            if (!decision.accepted) {
                AppendFrame({{"protocol", kProtocolVersion}, {"type", "join_error"},
                             {"message", decision.message}},
                            &peer->outbound);
                peer->goodbye = true;
                return;
            }
            peer->player_id = decision.player_id;
            peer->joined = true;
            Json snapshot = snapshot_provider();
            AppendFrame({{"protocol", kProtocolVersion}, {"type", "join_ok"},
                         {"player_id", decision.player_id}, {"token", decision.token},
                         {"message", decision.message}, {"last_sequence", decision.last_sequence},
                         {"state", snapshot}},
                        &peer->outbound);
            return;
        }
        if (message.at("type") == "ping") {
            // 原样回传伙伴的 64 位毫秒时间戳，防止设备运行较久后缩窄成 int 导致延迟失真。
            AppendFrame({{"protocol", kProtocolVersion}, {"type", "pong"},
                         {"time", message.value("time", int64_t{0})}}, &peer->outbound);
            return;
        }
        const Command command = CommandFromJson(message);
        Json reply = on_command(peer->player_id, command);
        AppendFrame(reply, &peer->outbound);
    }

    void HostLoop() {
        while (running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            while (running) {
                sockaddr_storage address{};
                socklen_t size = sizeof(address);
                SocketHandle child = accept(listen_socket, reinterpret_cast<sockaddr*>(&address), &size);
                if (child == kInvalidSocket) break;
                if (!SetNonBlocking(child)) {
                    CloseSocket(child);
                    continue;
                }
                // 广播也会遍历 peers，插入新连接时必须使用与广播相同的锁。
                std::lock_guard<std::mutex> lock(command_mutex);
                if (peers.size() >= 4) {
                    CloseSocket(child);  // 连接数上限包括尚未完成入房握手的套接字。
                    continue;
                }
#ifdef _WIN32
                BOOL no_delay = TRUE;
                setsockopt(child, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&no_delay), sizeof(no_delay));
#else
                int no_delay = 1;
                setsockopt(child, IPPROTO_TCP, TCP_NODELAY, &no_delay, sizeof(no_delay));
#endif
                auto inserted = peers.emplace(child, Peer{});
                inserted.first->second.socket = child;
            }
            for (auto iterator = peers.begin(); iterator != peers.end();) {
                Peer& peer = iterator->second;
                std::lock_guard<std::mutex> peer_lock(command_mutex);
                bool connected = Clock::now() - peer.last_received < kIdleTimeout;
                try {
                    while (running && connected && !peer.goodbye && peer.outbound.size() < kMaxOutboundBytes) {
#ifdef _WIN32
                        const int received = recv(peer.socket, peer.receive_bytes.data(),
                                                  static_cast<int>(peer.receive_bytes.size()), 0);
#else
                        const int received = static_cast<int>(recv(peer.socket, peer.receive_bytes.data(),
                                                                   peer.receive_bytes.size(), 0));
#endif
                        if (received == 0) {
                            connected = false;
                            break;
                        }
                        if (received < 0) {
                            if (WouldBlock()) break;
                            connected = false;
                            break;
                        }
                        peer.last_received = Clock::now();
                        auto messages = peer.inbound.Take(peer.receive_bytes.data(),
                                                          static_cast<size_t>(received));
                        for (const Json& message : messages) {
                            ProcessClientPacket(message, &peer);
                            if (peer.goodbye) break;
                        }
                    }
                    if (connected) Flush(&peer);
                    if (peer.goodbye && peer.outbound.empty()) connected = false;
                } catch (const std::exception&) {
                    // 单个连接的数据或收发失败只影响该连接，主机可继续等待重连。
                    connected = false;
                }
                if (!connected) {
                    if (peer.joined && on_disconnect) on_disconnect(peer.player_id);
                    CloseSocket(peer.socket);
                    iterator = peers.erase(iterator);
                } else {
                    ++iterator;
                }
            }
        }
        std::lock_guard<std::mutex> lock(command_mutex);
        for (auto& [socket, peer] : peers) CloseSocket(socket);
        peers.clear();
    }

    void ClientLoop(const std::string& host, uint16_t port, const std::string& token,
                    const std::string& name) {
        SocketEnvironment environment;
        if (!environment.ready) {
            NotifyError("系统网络初始化失败");
            return;
        }
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* addresses = nullptr;
        const std::string service = std::to_string(port);
        if (getaddrinfo(host.c_str(), service.c_str(), &hints, &addresses) != 0) {
            NotifyError("房主 IP 无效，请输入类似 192.168.1.20 的地址");
            return;
        }
        bool connected = false;
        for (addrinfo* current = addresses; current != nullptr && running; current = current->ai_next) {
            client_socket = socket(current->ai_family, current->ai_socktype, current->ai_protocol);
            if (client_socket == kInvalidSocket) continue;
            sockaddr_storage address{};
            std::memcpy(&address, current->ai_addr, std::min(static_cast<size_t>(current->ai_addrlen), sizeof(address)));
            connected = ConnectWithTimeout(client_socket, address,
                                           static_cast<socklen_t>(current->ai_addrlen), 5000, running);
            if (connected) break;
            CloseSocket(client_socket);
            client_socket = kInvalidSocket;
        }
        freeaddrinfo(addresses);
        if (!connected) {
            if (running) NotifyError("无法连接：请检查同一 Wi-Fi、房主 IP，并在房主电脑点“放行防火墙”放行 TCP 47077");
            return;
        }
        std::string outbound;
        AppendFrame({{"protocol", kProtocolVersion}, {"type", "join"}, {"token", token},
                     {"name", name.substr(0, 24)}}, &outbound);
        PacketBuffer incoming;
        std::array<char, 4096> bytes{};
        auto last_ping = Clock::now();
        auto last_received = last_ping;
        bool join_rejected = false;
        while (running && connected && Clock::now() - last_received < kIdleTimeout) {
            FlushRaw(&outbound);
            if (!outbound.empty()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }
            const int received = static_cast<int>(recv(client_socket, bytes.data(),
                                                        static_cast<int>(bytes.size()), 0));
            if (received == 0 || (received < 0 && !WouldBlock())) {
                connected = false;
                break;
            }
            try {
                if (received > 0) {
                    last_received = Clock::now();
                    auto messages = incoming.Take(bytes.data(), static_cast<size_t>(received));
                    for (const Json& message : messages) {
                        if (on_message) on_message(message);
                        if (message.at("type") == "join_error") {
                            // UI 已收到房主给出的具体原因，避免随后用笼统的断线提示覆盖它。
                            join_rejected = true;
                            break;
                        }
                    }
                }
            } catch (const std::exception&) {
                connected = false;
                break;
            }
            if (join_rejected) break;
            {
                std::lock_guard<std::mutex> lock(command_mutex);
                while (!pending_commands.empty() && outbound.size() < kMaxOutboundBytes) {
                    AppendFrame(CommandToJson(pending_commands.front()), &outbound);
                    pending_commands.pop_front();
                }
            }
            const auto now = Clock::now();
            if (now - last_ping >= kPingInterval) {
                const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now.time_since_epoch()).count();
                AppendFrame({{"protocol", kProtocolVersion}, {"type", "ping"}, {"time", milliseconds}},
                            &outbound);
                last_ping = now;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CloseSocket(client_socket);
        client_socket = kInvalidSocket;
        if (running && !join_rejected) NotifyError("连接已断开或两台设备版本不一致，请使用同一版本并检查防火墙后重试");
    }

    void FlushRaw(std::string* outbound) {
        while (!outbound->empty()) {
#ifdef _WIN32
            const int sent = send(client_socket, outbound->data(), static_cast<int>(outbound->size()), 0);
#else
            const int sent = static_cast<int>(send(client_socket, outbound->data(), outbound->size(), MSG_NOSIGNAL));
#endif
            if (sent > 0) {
                outbound->erase(0, static_cast<size_t>(sent));
            } else if (sent < 0 && WouldBlock()) {
                return;
            } else {
                throw std::runtime_error("Connection lost");
            }
        }
    }
};

LanTransport::LanTransport() : impl_(std::make_unique<Impl>()) {}

bool LanTransport::running() const { return impl_->running.load(); }

uint16_t LanTransport::BoundPort() const { return impl_->bound_port; }

LanTransport::~LanTransport() { Stop(); }

bool LanTransport::StartHost(uint16_t port, JoinHandler on_join, CommandHandler on_command,
                              DisconnectHandler on_disconnect, SnapshotProvider snapshot_provider,
                              ErrorHandler on_error) {
    Stop();
    static SocketEnvironment environment;
    if (!environment.ready) return false;
    impl_->on_join = std::move(on_join);
    impl_->on_command = std::move(on_command);
    impl_->on_disconnect = std::move(on_disconnect);
    impl_->snapshot_provider = std::move(snapshot_provider);
    impl_->on_error = std::move(on_error);
    impl_->listen_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (impl_->listen_socket == kInvalidSocket) return false;
    // Winsock 的 SO_REUSEADDR 会允许两个房主抢同一监听端口。
    // Windows 独占端口，其他平台沿用便于房主重开的地址重用语义。
#ifdef _WIN32
    constexpr int bind_option = SO_EXCLUSIVEADDRUSE;
#else
    constexpr int bind_option = SO_REUSEADDR;
#endif
    const int enabled = 1;
    if (setsockopt(impl_->listen_socket, SOL_SOCKET, bind_option,
                   reinterpret_cast<const char*>(&enabled), sizeof(enabled)) != 0) {
        CloseSocket(impl_->listen_socket);
        impl_->listen_socket = kInvalidSocket;
        return false;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    if (bind(impl_->listen_socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
        listen(impl_->listen_socket, 4) != 0 || !SetNonBlocking(impl_->listen_socket)) {
        CloseSocket(impl_->listen_socket);
        impl_->listen_socket = kInvalidSocket;
        return false;
    }
    sockaddr_in bound{};
    socklen_t bound_size = static_cast<socklen_t>(sizeof(bound));
    if (getsockname(impl_->listen_socket, reinterpret_cast<sockaddr*>(&bound), &bound_size) != 0) {
        CloseSocket(impl_->listen_socket);
        impl_->listen_socket = kInvalidSocket;
        return false;
    }
    impl_->bound_port = ntohs(bound.sin_port);
    impl_->running = true;
    impl_->worker = std::thread([this] { impl_->HostLoop(); });
    return true;
}

void LanTransport::StartClient(const std::string& host, uint16_t port, const std::string& token,
                                const std::string& name, JsonHandler on_message,
                                ErrorHandler on_error) {
    Stop();
    impl_->on_message = std::move(on_message);
    impl_->on_error = std::move(on_error);
    impl_->running = true;
    // 捕获地址和凭据的副本。启动函数返回后，调用者传入的字符串可能已经销毁。
    impl_->worker = std::thread([this, host, port, token, name] {
        try {
            impl_->ClientLoop(host, port, token, name);
        } catch (const std::exception&) {
            if (impl_->running) impl_->NotifyError("网络发送失败，请重新连接");
        }
        CloseSocket(impl_->client_socket);
        impl_->client_socket = kInvalidSocket;
        impl_->running = false;
    });
}

void LanTransport::SendCommand(const Command& command) {
    std::lock_guard<std::mutex> lock(impl_->command_mutex);
    if (impl_->pending_commands.size() >= 32) impl_->pending_commands.pop_front();
    impl_->pending_commands.push_back(command);
}

void LanTransport::BroadcastSnapshots() {
    if (!impl_->running || !impl_->snapshot_provider) return;
    const Json snapshot = impl_->snapshot_provider();
    // 调用房间快照提供者并序列化后再加传输锁，避免主线程同时持有房间锁和传输锁。
    // 同一帧的 JSON 只编码一次，所有已入房的连接都能复用。
    const std::string payload = EncodeMessage(snapshot);
    std::lock_guard<std::mutex> lock(impl_->command_mutex);
    for (auto& [socket, peer] : impl_->peers) {
        if (peer.joined && !peer.goodbye && peer.outbound.size() < kMaxOutboundBytes) {
            AppendPayload(payload, &peer.outbound);
        }
    }
}

void LanTransport::Stop() {
    // 套接字均为非阻塞。先通知退出，再等待工作线程释放连接，最后清理句柄和回调。
    // 不在 join 前关闭线程正在使用的句柄，也不能持有它退出时需要的 command_mutex。
    impl_->running = false;
    if (impl_->worker.joinable()) impl_->worker.join();
    CloseSocket(impl_->listen_socket);
    CloseSocket(impl_->client_socket);
    impl_->listen_socket = kInvalidSocket;
    impl_->client_socket = kInvalidSocket;
    impl_->bound_port = 0;
    std::lock_guard<std::mutex> lock(impl_->command_mutex);
    impl_->pending_commands.clear();
    impl_->on_message = nullptr;
    impl_->on_error = nullptr;
    impl_->on_join = nullptr;
    impl_->on_command = nullptr;
    impl_->on_disconnect = nullptr;
    impl_->snapshot_provider = nullptr;
}

}  // namespace kitchen
