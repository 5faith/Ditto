#include "ditto/platform/hotkey.h"
#include "ditto/platform/network.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

namespace ditto::platform {

std::string HotkeySpec::toString() const {
    std::string out;
    if (modifiers & kModCtrl) out += "Ctrl+";
    if (modifiers & kModAlt) out += "Alt+";
    if (modifiers & kModShift) out += "Shift+";
    if (modifiers & kModMeta) out += "Meta+";
    out += key;
    return out;
}

HotkeySpec HotkeySpec::fromString(const std::string& text) {
    HotkeySpec spec;
    std::string token;
    std::stringstream ss(text);
    std::vector<std::string> parts;
    while (std::getline(ss, token, '+')) {
        if (!token.empty()) {
            parts.push_back(token);
        }
    }
    if (parts.empty()) {
        return spec;
    }
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        std::string mod = parts[i];
        std::transform(mod.begin(), mod.end(), mod.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (mod == "ctrl" || mod == "control") spec.modifiers |= kModCtrl;
        else if (mod == "alt") spec.modifiers |= kModAlt;
        else if (mod == "shift") spec.modifiers |= kModShift;
        else if (mod == "meta" || mod == "cmd" || mod == "command" || mod == "super" || mod == "win")
            spec.modifiers |= kModMeta;
    }
    spec.key = parts.back();
    return spec;
}

HotkeySpec HotkeySpec::defaultQuickPaste() {
    HotkeySpec spec;
    spec.modifiers = kModCtrl;
    spec.key = "`";
    return spec;
}

namespace sync {

namespace {

void appendU32(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value & 0xFF));
    out.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>((value >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((value >> 24) & 0xFF));
}

uint32_t readU32(const uint8_t* data) {
    return static_cast<uint32_t>(data[0]) |
           (static_cast<uint32_t>(data[1]) << 8) |
           (static_cast<uint32_t>(data[2]) << 16) |
           (static_cast<uint32_t>(data[3]) << 24);
}

} // namespace

std::vector<uint8_t> encodeMessage(const Message& message) {
    std::vector<uint8_t> out;
    appendU32(out, kMagic);
    appendU32(out, static_cast<uint32_t>(message.type));
    appendU32(out, static_cast<uint32_t>(message.name.size()));
    appendU32(out, static_cast<uint32_t>(message.payload.size()));
    out.insert(out.end(), message.name.begin(), message.name.end());
    out.insert(out.end(), message.payload.begin(), message.payload.end());
    return out;
}

bool decodeMessage(const std::vector<uint8_t>& bytes, Message& out) {
    if (bytes.size() < 16) {
        return false;
    }
    if (readU32(bytes.data()) != kMagic) {
        return false;
    }
    uint32_t type = readU32(bytes.data() + 4);
    uint32_t nameLen = readU32(bytes.data() + 8);
    uint32_t payloadLen = readU32(bytes.data() + 12);
    if (bytes.size() != 16 + static_cast<size_t>(nameLen) + static_cast<size_t>(payloadLen)) {
        return false;
    }
    out.type = static_cast<MessageType>(type);
    out.name.assign(reinterpret_cast<const char*>(bytes.data() + 16), nameLen);
    out.payload.assign(bytes.begin() + 16 + nameLen, bytes.end());
    return true;
}

bool writeMessage(ISocket& socket, const Message& message) {
    return socket.sendAll(encodeMessage(message));
}

bool readMessage(ISocket& socket, Message& out) {
    std::vector<uint8_t> header;
    if (!socket.recvAll(header, 16)) {
        return false;
    }
    if (readU32(header.data()) != kMagic) {
        return false;
    }
    uint32_t nameLen = readU32(header.data() + 8);
    uint32_t payloadLen = readU32(header.data() + 12);
    if (nameLen > 1024 * 1024 || payloadLen > 64 * 1024 * 1024) {
        return false;
    }
    std::vector<uint8_t> body;
    if (nameLen + payloadLen > 0) {
        if (!socket.recvAll(body, nameLen + payloadLen)) {
            return false;
        }
    }
    std::vector<uint8_t> full = header;
    full.insert(full.end(), body.begin(), body.end());
    return decodeMessage(full, out);
}

} // namespace sync

} // namespace ditto::platform
