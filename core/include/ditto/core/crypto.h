#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ditto::core {

// Cross-platform port of the legacy EncryptDecrypt format: AES-256-CBC with
// SHA-256 header/content integrity, compatible with Windows Ditto payloads.
class Crypto {
public:
    static std::vector<uint8_t> encrypt(const std::vector<uint8_t>& plain,
                                        const std::string& password);
    static std::vector<uint8_t> decrypt(const std::vector<uint8_t>& cipher,
                                        const std::string& password);

    static std::vector<uint8_t> sha256(const std::vector<uint8_t>& data);
    static std::string sha256Hex(const std::vector<uint8_t>& data);
    static std::string sha256Hex(const std::string& text);
    static std::string randomHex(size_t byteCount);
};

} // namespace ditto::core
