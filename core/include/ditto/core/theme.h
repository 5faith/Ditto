#pragma once

#include <map>
#include <optional>
#include <string>
#include <tuple>

namespace ditto::core {

// Reader for the legacy Ditto theme XML files (resources/Themes/*.xml).
class Theme {
public:
    std::map<std::string, std::string> entries;

    static Theme loadFromFile(const std::string& path);
    static Theme fromXml(const std::string& xml);
    static Theme classic();
    static Theme dark();

    std::string get(const std::string& key, const std::string& fallback = {}) const;
    std::optional<std::tuple<int, int, int>> rgb(const std::string& key) const;

private:
    static std::optional<std::tuple<int, int, int>> parseRgb(const std::string& value);
};

} // namespace ditto::core
