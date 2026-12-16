#include "network_internal.h"

#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using socket_t = SOCKET;
static constexpr socket_t kInvalidSocket = INVALID_SOCKET;
static void closeSocket(socket_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
static constexpr socket_t kInvalidSocket = -1;
static void closeSocket(socket_t s) { ::close(s); }
#endif

namespace ditto::platform {
namespace {

#ifdef _WIN32
struct WinsockInit {
    WinsockInit() {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    }
    ~WinsockInit() {
        WSACleanup();
    }
};
#endif

void ensureSocketsInitialized() {
#ifdef _WIN32
    static WinsockInit init;
    (void)init;
#endif
}

class TcpSocket : public ISocket {
public:
    TcpSocket() {
        ensureSocketsInitialized();
    }
    ~TcpSocket() override { close(); }

    TcpSocket(socket_t handle, bool listening) : handle_(handle), listening_(listening) {
        ensureSocketsInitialized();
    }

    bool bind(uint16_t port) override {
        close();
        socket_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kInvalidSocket) return false;
        int reuse = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);
        if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            closeSocket(s);
            return false;
        }
        sockaddr_in bound{};
        socklen_t len = sizeof(bound);
        if (getsockname(s, reinterpret_cast<sockaddr*>(&bound), &len) == 0) {
            port_ = ntohs(bound.sin_port);
        } else {
            port_ = port;
        }
        handle_ = s;
        return true;
    }

    bool listen(int backlog) override {
        if (handle_ == kInvalidSocket) return false;
        if (::listen(handle_, backlog) != 0) return false;
        listening_ = true;
        return true;
    }

    std::unique_ptr<ISocket> accept() override {
        if (handle_ == kInvalidSocket) return nullptr;
        socket_t client = ::accept(handle_, nullptr, nullptr);
        if (client == kInvalidSocket) return nullptr;
        return std::make_unique<TcpSocket>(client, false);
    }

    bool connect(const std::string& host, uint16_t port) override {
        close();
        socket_t s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == kInvalidSocket) return false;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
            closeSocket(s);
            return false;
        }
        if (::connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            closeSocket(s);
            return false;
        }
        handle_ = s;
        return true;
    }

    bool sendAll(const std::vector<uint8_t>& data) override {
        if (handle_ == kInvalidSocket) return false;
        size_t sent = 0;
        while (sent < data.size()) {
            auto n = ::send(handle_, reinterpret_cast<const char*>(data.data() + sent),
                            static_cast<int>(data.size() - sent), 0);
            if (n <= 0) return false;
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    bool recvAll(std::vector<uint8_t>& data, size_t length) override {
        data.assign(length, 0);
        if (handle_ == kInvalidSocket) return false;
        size_t received = 0;
        while (received < length) {
            auto n = ::recv(handle_, reinterpret_cast<char*>(data.data() + received),
                            static_cast<int>(length - received), 0);
            if (n <= 0) return false;
            received += static_cast<size_t>(n);
        }
        return true;
    }

    uint16_t localPort() const override { return port_; }
    bool isOpen() const override { return handle_ != kInvalidSocket; }

    void close() override {
        if (handle_ != kInvalidSocket) {
            closeSocket(handle_);
            handle_ = kInvalidSocket;
        }
        listening_ = false;
    }

private:
    socket_t handle_ = kInvalidSocket;
    uint16_t port_ = 0;
    bool listening_ = false;
};

class TcpNetwork : public INetwork {
public:
    std::unique_ptr<ISocket> createTcp() override {
        return std::make_unique<TcpSocket>();
    }
};

} // namespace

std::unique_ptr<INetwork> createTcpNetwork() {
    return std::make_unique<TcpNetwork>();
}

} // namespace ditto::platform
