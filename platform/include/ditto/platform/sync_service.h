#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "network.h"

namespace ditto::platform {

struct SyncHandlers {
    std::function<void(const std::string& text)> onClip;
    std::function<void(const std::string& name, const std::vector<uint8_t>& data)> onFile;
};

// GlobalClips LAN sync server. Listens on a TCP port in a background thread,
// decodes length-prefixed messages and dispatches clip/file payloads.
class SyncServer {
public:
    SyncServer(INetwork& network, uint16_t port, SyncHandlers handlers);
    ~SyncServer();

    SyncServer(const SyncServer&) = delete;
    SyncServer& operator=(const SyncServer&) = delete;

    bool start();
    void stop();
    uint16_t port() const;
    bool isRunning() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// One-shot client helpers. They send a Hello + payload and wait for an Ack.
bool syncSendClip(INetwork& network, const std::string& host, uint16_t port,
                  const std::string& text);
bool syncSendFile(INetwork& network, const std::string& host, uint16_t port,
                  const std::string& name, const std::vector<uint8_t>& data);

} // namespace ditto::platform
