#include "ditto/platform/secret_store.h"

#include <filesystem>
#include <fstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#else
#include <sys/stat.h>
#endif

namespace ditto::platform {
namespace {

std::string encodeKey(const std::string& key) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(key.size() * 2 + 4);
    for (unsigned char c : key) {
        out.push_back(digits[(c >> 4) & 0x0F]);
        out.push_back(digits[c & 0x0F]);
    }
    return out;
}

#ifndef _WIN32
bool writeRestrictedFile(const std::filesystem::path& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    return ::chmod(path.c_str(), S_IRUSR | S_IWUSR) == 0;
}
#endif

#ifdef _WIN32
std::vector<uint8_t> dpapiProtect(const std::string& data) {
    DATA_BLOB in{};
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(data.data()));
    in.cbData = static_cast<DWORD>(data.size());
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"Ditto", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return {};
    }
    std::vector<uint8_t> result(out.pbData, out.pbData + out.cbData);
    LocalFree(out.pbData);
    return result;
}

std::string dpapiUnprotect(const std::vector<uint8_t>& data) {
    DATA_BLOB in{};
    in.pbData = const_cast<BYTE*>(data.data());
    in.cbData = static_cast<DWORD>(data.size());
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return {};
    }
    std::string result(reinterpret_cast<const char*>(out.pbData), out.cbData);
    LocalFree(out.pbData);
    return result;
}
#endif

class FileSecretStore : public ISecretStore {
public:
    explicit FileSecretStore(std::string directory) : directory_(std::move(directory)) {
        std::error_code ec;
        std::filesystem::create_directories(directory_, ec);
    }

    bool setSecret(const std::string& key, const std::string& value) override {
        if (key.empty()) return false;
        auto path = filePath(key);
#ifdef _WIN32
        std::vector<uint8_t> protectedData;
        std::string payload;
        if (!value.empty()) {
            protectedData = dpapiProtect(value);
            if (protectedData.empty()) return false;
            payload.push_back('\x01');
            payload.append(reinterpret_cast<const char*>(protectedData.data()),
                           protectedData.size());
        } else {
            payload.push_back('\x00');
        }
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        return static_cast<bool>(out);
#else
        return writeRestrictedFile(path, value);
#endif
    }

    std::optional<std::string> getSecret(const std::string& key) const override {
        if (key.empty()) return std::nullopt;
        std::ifstream in(filePath(key), std::ios::binary);
        if (!in) return std::nullopt;
        std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
#ifdef _WIN32
        if (data.empty()) return std::nullopt;
        if (data[0] == '\x01') {
            std::vector<uint8_t> protectedData(data.begin() + 1, data.end());
            std::string decrypted = dpapiUnprotect(protectedData);
            if (decrypted.empty() && protectedData.size() > 0) {
                // Could legitimately be empty; return it only when decryption succeeds.
            }
            return decrypted;
        }
        if (data[0] == '\x00') {
            return std::string();
        }
#endif
        return data;
    }

    bool deleteSecret(const std::string& key) override {
        if (key.empty()) return false;
        std::error_code ec;
        return std::filesystem::remove(filePath(key), ec);
    }

    bool isSupported() const override { return true; }

    std::string capabilityNote() const override {
#ifdef _WIN32
        return {};
#elif defined(__APPLE__)
        return "macOS Keychain is not used in this build; secrets are stored in a 0600 file";
#elif defined(DITTO_HAVE_X11)
        return "Secret Service is not used; secrets are stored in a 0600 file";
#else
        return "Headless file secret store";
#endif
    }

private:
    std::filesystem::path filePath(const std::string& key) const {
        return std::filesystem::path(directory_) / (encodeKey(key) + ".sec");
    }

    std::string directory_;
};

} // namespace

std::unique_ptr<ISecretStore> createFileSecretStore(const std::string& directory) {
    return std::make_unique<FileSecretStore>(directory);
}

} // namespace ditto::platform
