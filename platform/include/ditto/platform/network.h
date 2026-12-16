#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ditto::platform {

class ISocket {
public:
    virtual ~ISocket() = default;

    virtual bool bind(uint16_t port) = 0;
    virtual bool listen(int backlog = 4) = 0;
    virtual std::unique_ptr<ISocket> accept() = 0;
    virtual bool connect(const std::string& host, uint16_t port) = 0;

    virtual bool sendAll(const std::vector<uint8_t>& data) = 0;
    virtual bool recvAll(std::vector<uint8_t>& data, size_t length) = 0;

    virtual uint16_t localPort() const = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
};

class INetwork {
public:
    virtual ~INetwork() = default;
    virtual std::unique_ptr<ISocket> createTcp() = 0;
};

// Minimal LAN sync protocol (GlobalClips baseline): clipboard clips and files
// are exchanged as length-prefixed records over a TCP connection.
namespace sync {

inline constexpr uint32_t kMagic = 0x44495454; // "DITT"

enum class MessageType : uint32_t {
    Hello = 1,
    Clip = 2,
    File = 3,
    Ack = 4,
};

struct Message {
    MessageType type = MessageType::Hello;
    std::string name;
    std::vector<uint8_t> payload;
};

std::vector<uint8_t> encodeMessage(const Message& message);
bool decodeMessage(const std::vector<uint8_t>& bytes, Message& out);
bool readMessage(ISocket& socket, Message& out);
bool writeMessage(ISocket& socket, const Message& message);

} // namespace sync

} // namespace ditto::platform
