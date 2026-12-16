#include "ditto/platform/sync_service.h"

#include <atomic>
#include <thread>

namespace ditto::platform {

struct SyncServer::Impl {
    INetwork& network;
    uint16_t requestedPort;
    uint16_t boundPort = 0;
    SyncHandlers handlers;
    std::unique_ptr<ISocket> listener;
    std::thread thread;
    std::atomic<bool> running{false};

    Impl(INetwork& net, uint16_t port, SyncHandlers h)
        : network(net), requestedPort(port), handlers(std::move(h)) {}

    ~Impl() { stopInternal(); }

    bool start() {
        if (running.load()) {
            return true;
        }
        listener = network.createTcp();
        if (!listener->bind(requestedPort)) {
            listener.reset();
            return false;
        }
        if (!listener->listen(4)) {
            listener.reset();
            return false;
        }
        boundPort = listener->localPort();
        running = true;
        thread = std::thread([this] { loop(); });
        return true;
    }

    void stopInternal() {
        if (!running.exchange(false)) {
            return;
        }
        // Wake a blocked accept() with a short-lived loopback connection.
        auto waker = network.createTcp();
        if (waker && boundPort != 0) {
            waker->connect("127.0.0.1", boundPort);
        }
        if (thread.joinable()) {
            thread.join();
        }
        if (listener) {
            listener->close();
            listener.reset();
        }
        boundPort = 0;
    }

    void loop() {
        while (running.load()) {
            auto client = listener->accept();
            if (!client) {
                break;
            }
            if (!running.load()) {
                break;
            }
            sync::Message message;
            while (sync::readMessage(*client, message)) {
                if (message.type == sync::MessageType::Clip) {
                    if (handlers.onClip) {
                        handlers.onClip(std::string(message.payload.begin(), message.payload.end()));
                    }
                } else if (message.type == sync::MessageType::File) {
                    if (handlers.onFile) {
                        handlers.onFile(message.name, message.payload);
                    }
                }
                sync::Message ack;
                ack.type = sync::MessageType::Ack;
                ack.name = "ack";
                sync::writeMessage(*client, ack);
            }
            client->close();
        }
    }
};

SyncServer::SyncServer(INetwork& network, uint16_t port, SyncHandlers handlers)
    : impl_(std::make_unique<Impl>(network, port, std::move(handlers))) {}

SyncServer::~SyncServer() = default;

bool SyncServer::start() {
    return impl_->start();
}

void SyncServer::stop() {
    impl_->stopInternal();
}

uint16_t SyncServer::port() const {
    return impl_->boundPort;
}

bool SyncServer::isRunning() const {
    return impl_->running.load();
}

namespace {

bool sendHello(ISocket& socket) {
    sync::Message hello;
    hello.type = sync::MessageType::Hello;
    hello.name = "ditto";
    return sync::writeMessage(socket, hello);
}

bool waitForAck(ISocket& socket) {
    sync::Message reply;
    if (!sync::readMessage(socket, reply)) {
        return false;
    }
    return reply.type == sync::MessageType::Ack;
}

} // namespace

bool syncSendClip(INetwork& network, const std::string& host, uint16_t port,
                  const std::string& text) {
    auto socket = network.createTcp();
    if (!socket || !socket->connect(host, port)) {
        return false;
    }
    if (!sendHello(*socket)) {
        return false;
    }
    sync::Message message;
    message.type = sync::MessageType::Clip;
    message.name = "clip";
    message.payload.assign(text.begin(), text.end());
    if (!sync::writeMessage(*socket, message)) {
        return false;
    }
    bool ok = waitForAck(*socket);
    socket->close();
    return ok;
}

bool syncSendFile(INetwork& network, const std::string& host, uint16_t port,
                  const std::string& name, const std::vector<uint8_t>& data) {
    auto socket = network.createTcp();
    if (!socket || !socket->connect(host, port)) {
        return false;
    }
    if (!sendHello(*socket)) {
        return false;
    }
    sync::Message message;
    message.type = sync::MessageType::File;
    message.name = name;
    message.payload = data;
    if (!sync::writeMessage(*socket, message)) {
        return false;
    }
    bool ok = waitForAck(*socket);
    socket->close();
    return ok;
}

} // namespace ditto::platform
