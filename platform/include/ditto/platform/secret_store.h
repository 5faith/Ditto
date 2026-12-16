#pragma once

#include <optional>
#include <string>

namespace ditto::platform {

// Platform-backed storage for small secrets (master password, encryption key).
// Windows uses DPAPI-protected files; macOS/Linux fall back to a permission
// restricted file (capabilityNote explains the active backend).
class ISecretStore {
public:
    virtual ~ISecretStore() = default;

    virtual bool setSecret(const std::string& key, const std::string& value) = 0;
    virtual std::optional<std::string> getSecret(const std::string& key) const = 0;
    virtual bool deleteSecret(const std::string& key) = 0;
    virtual bool isSupported() const = 0;
    virtual std::string capabilityNote() const = 0;
};

} // namespace ditto::platform
