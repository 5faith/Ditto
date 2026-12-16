#pragma once

#include <map>
#include <string>

namespace ditto::core {

// INI-style key/value store. Keys keep the same names and section semantics as
// the legacy Ditto configuration so existing settings can be imported.
class ConfigStore {
public:
    ConfigStore() = default;
    explicit ConfigStore(const std::string& path);

    void load(const std::string& path);
    void save() const;
    void saveAs(const std::string& path) const;
    const std::string& path() const { return path_; }
    bool isDirty() const { return dirty_; }

    std::string getString(const std::string& section, const std::string& key,
                          const std::string& fallback = {}) const;
    int getInt(const std::string& section, const std::string& key, int fallback = 0) const;
    double getDouble(const std::string& section, const std::string& key, double fallback = 0.0) const;
    bool getBool(const std::string& section, const std::string& key, bool fallback = false) const;

    void setString(const std::string& section, const std::string& key, const std::string& value);
    void setInt(const std::string& section, const std::string& key, int value);
    void setDouble(const std::string& section, const std::string& key, double value);
    void setBool(const std::string& section, const std::string& key, bool value);
    bool remove(const std::string& section, const std::string& key);
    bool has(const std::string& section, const std::string& key) const;

    const std::map<std::string, std::map<std::string, std::string>>& sections() const { return data_; }

private:
    std::string path_;
    std::map<std::string, std::map<std::string, std::string>> data_;
    mutable bool dirty_ = false;
};

} // namespace ditto::core
