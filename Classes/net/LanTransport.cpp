#include "LanTransport.h"

#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <map>
#include <sstream>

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

bool WaitWritable(SocketHandle socket, int timeout_ms) {
    fd_set write_set;
    FD_ZERO(&write_set);
    FD_SET(socket, &write_set);
    timeval timeout{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
#ifdef _WIN32
    return select(0, nullptr, &write_set, nullptr, &timeout) == 1;
#else
    return select(socket + 1, nullptr, &write_set, nullptr, &timeout) == 1;
#endif
}

bool ConnectWithTimeout(SocketHandle socket, const sockaddr_storage& address, socklen_t length,
                        int timeout_ms) {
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
    if (result != 0 && !WaitWritable(socket, timeout_ms)) {
        return false;
    }
    int error = 0;
    socklen_t error_size = static_cast<socklen_t>(sizeof(error));
    return getsockopt(socket, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &error_size) == 0 &&
           error == 0;
}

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

class PacketBuffer {
public:
    std::deque<Json> Take(const char* bytes, size_t size) {
        if (buffer_.size() + size > kMaxPacketBytes + 4) {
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

struct Peer {
    SocketHandle socket{kInvalidSocket};
    int player_id{1};
    bool joined{false};
    bool goodbye{false};
    std::string outbound;
    PacketBuffer inbound;
    std::array<char, 4096> receive_bytes{};
};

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

struct LanTransport::Impl {
    std::atomic<bool> running{false};
    std::thread worker;
    SocketHandle listen_socket{kInvalidSocket};
    SocketHandle client_socket{kInvalidSocket};
    uint16_t bound_port{0};
    std::map<SocketHandle, Peer> peers;
    std::deque<Command> pending_commands;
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
            AppendFrame({{"protocol", kProtocolVersion}, {"type", "pong"},
                         {"time", message.value("time", 0)}}, &peer->outbound);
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
                if (peers.size() >= 4) {
                    CloseSocket(child);  // Includes unauthenticated sockets; prevents resource exhaustion.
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
                bool connected = true;
                std::lock_guard<std::mutex> peer_lock(command_mutex);
                try {
                    while (true) {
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
                        auto messages = peer.inbound.Take(peer.receive_bytes.data(),
                                                          static_cast<size_t>(received));
                        for (const Json& message : messages) {
                            ProcessClientPacket(message, &peer);
                        }
                    }
                    Flush(&peer);
                    if (peer.goodbye && peer.outbound.empty()) connected = false;
                } catch (const std::exception&) {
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
            connected = ConnectWithTimeout(client_socket, address, static_cast<socklen_t>(current->ai_addrlen), 5000);
            if (connected) break;
            CloseSocket(client_socket);
            client_socket = kInvalidSocket;
        }
        freeaddrinfo(addresses);
        if (!connected) {
            NotifyError("连接超时：请确认同一 Wi-Fi、IP 地址、端口和房主界面");
            return;
        }
        std::string outbound;
        AppendFrame({{"protocol", kProtocolVersion}, {"type", "join"}, {"token", token},
                     {"name", name.substr(0, 24)}}, &outbound);
        PacketBuffer incoming;
        std::array<char, 4096> bytes{};
        auto last_ping = std::chrono::steady_clock::now();
        while (running && connected) {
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
                    auto messages = incoming.Take(bytes.data(), static_cast<size_t>(received));
                    for (const Json& message : messages) {
                        if (on_message) on_message(message);
                    }
                }
            } catch (const std::exception&) {
                connected = false;
                break;
            }
            {
                std::lock_guard<std::mutex> lock(command_mutex);
                while (!pending_commands.empty() && outbound.size() < kMaxOutboundBytes) {
                    AppendFrame(CommandToJson(pending_commands.front()), &outbound);
                    pending_commands.pop_front();
                }
            }
            const auto now = std::chrono::steady_clock::now();
            if (now - last_ping >= std::chrono::seconds(3)) {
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
        if (running) NotifyError("网络已断开，点击“重连”保留当前席位");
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
    int reuse = 1;
    setsockopt(impl_->listen_socket, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));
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
    impl_->worker = std::thread([this, host, port, token, name] {
        try {
            impl_->ClientLoop(host, port, token, name);
        } catch (const std::exception&) {
            if (impl_->running) impl_->NotifyError("网络发送失败，请重新连接");
        }
        CloseSocket(impl_->client_socket);
        impl_->client_socket = kInvalidSocket;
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
    // Encode once outside the lock instead of serializing per peer while the
    // network thread may be waiting for the same mutex.
    const std::string payload = EncodeMessage(snapshot);
    std::lock_guard<std::mutex> lock(impl_->command_mutex);
    for (auto& [socket, peer] : impl_->peers) {
        if (peer.joined && !peer.goodbye && peer.outbound.size() < kMaxOutboundBytes) {
            AppendPayload(payload, &peer.outbound);
        }
    }
}

void LanTransport::Stop() {
    impl_->running = false;
#ifdef _WIN32
    if (impl_->listen_socket != kInvalidSocket) shutdown(impl_->listen_socket, SD_BOTH);
    if (impl_->client_socket != kInvalidSocket) shutdown(impl_->client_socket, SD_BOTH);
#else
    if (impl_->listen_socket >= 0) shutdown(impl_->listen_socket, SHUT_RDWR);
    if (impl_->client_socket >= 0) shutdown(impl_->client_socket, SHUT_RDWR);
#endif
    CloseSocket(impl_->listen_socket);
    CloseSocket(impl_->client_socket);
    impl_->listen_socket = kInvalidSocket;
    impl_->client_socket = kInvalidSocket;
    impl_->bound_port = 0;
    if (impl_->worker.joinable()) impl_->worker.join();
    // HostLoop has now released all peer sockets and the peer map.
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
