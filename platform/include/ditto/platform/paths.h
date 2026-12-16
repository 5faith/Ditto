#pragma once

#include <string>

namespace ditto::platform {

class IPaths {
public:
    virtual ~IPaths() = default;

    virtual std::string dataDir() const = 0;
    virtual std::string configDir() const = 0;
    virtual std::string cacheDir() const = 0;

    std::string databasePath() const { return dataDir() + "/Ditto.db"; }
    std::string settingsPath() const { return configDir() + "/Ditto.ini"; }
};

} // namespace ditto::platform
