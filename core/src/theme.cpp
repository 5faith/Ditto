#include "ditto/core/theme.h"

#include <cctype>
#include <fstream>
#include <regex>
#include <sstream>

#include "ditto/core/error.h"

namespace ditto::core {

std::optional<std::tuple<int, int, int>> Theme::parseRgb(const std::string& value) {
    static const std::regex rgbRegex(R"(RGB\s*\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\))");
    std::smatch match;
    if (!std::regex_search(value, match, rgbRegex)) {
        return std::nullopt;
    }
    return std::make_tuple(std::stoi(match[1].str()), std::stoi(match[2].str()),
                           std::stoi(match[3].str()));
}

Theme Theme::loadFromFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw DittoError("Failed to open theme file: " + path);
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return fromXml(ss.str());
}

Theme Theme::fromXml(const std::string& xml) {
    Theme theme;
    static const std::regex elementRegex(R"(<([A-Za-z_][A-Za-z0-9_]*)[^>]*>([^<]*)</\1\s*>)");
    for (auto it = std::sregex_iterator(xml.begin(), xml.end(), elementRegex);
         it != std::sregex_iterator(); ++it) {
        const std::smatch& match = *it;
        std::string value = match[2].str();
        // Trim whitespace.
        size_t b = 0;
        while (b < value.size() && std::isspace(static_cast<unsigned char>(value[b]))) ++b;
        size_t e = value.size();
        while (e > b && std::isspace(static_cast<unsigned char>(value[e - 1]))) --e;
        theme.entries[match[1].str()] = value.substr(b, e - b);
    }
    return theme;
}

Theme Theme::classic() {
    Theme theme;
    theme.entries["CaptionLeft"] = "RGB(122, 150, 223)";
    theme.entries["CaptionRight"] = "RGB(157, 185, 235)";
    theme.entries["CaptionTextColor"] = "RGB(255, 255, 255)";
    theme.entries["ListBoxOddRowsBG"] = "RGB(255, 255, 255)";
    theme.entries["ListBoxEvenRowsBG"] = "RGB(240, 240, 240)";
    theme.entries["ListBoxOddRowsText"] = "RGB(0, 0, 0)";
    theme.entries["ListBoxEvenRowsText"] = "RGB(0, 0, 0)";
    theme.entries["ListBoxSelectedBG"] = "RGB(30, 116, 211)";
    theme.entries["ListBoxSelectedText"] = "RGB(255, 255, 255)";
    theme.entries["MainWindowBG"] = "RGB(240, 240, 240)";
    return theme;
}

Theme Theme::dark() {
    Theme theme;
    theme.entries["CaptionLeft"] = "RGB(45, 53, 66)";
    theme.entries["CaptionRight"] = "RGB(60, 70, 85)";
    theme.entries["CaptionTextColor"] = "RGB(240, 240, 240)";
    theme.entries["ListBoxOddRowsBG"] = "RGB(32, 35, 40)";
    theme.entries["ListBoxEvenRowsBG"] = "RGB(42, 46, 52)";
    theme.entries["ListBoxOddRowsText"] = "RGB(230, 230, 230)";
    theme.entries["ListBoxEvenRowsText"] = "RGB(230, 230, 230)";
    theme.entries["ListBoxSelectedBG"] = "RGB(0, 120, 215)";
    theme.entries["ListBoxSelectedText"] = "RGB(255, 255, 255)";
    theme.entries["MainWindowBG"] = "RGB(28, 30, 34)";
    return theme;
}

std::string Theme::get(const std::string& key, const std::string& fallback) const {
    auto it = entries.find(key);
    return it == entries.end() ? fallback : it->second;
}

std::optional<std::tuple<int, int, int>> Theme::rgb(const std::string& key) const {
    auto it = entries.find(key);
    if (it == entries.end() || it->second.empty()) {
        return std::nullopt;
    }
    return parseRgb(it->second);
}

} // namespace ditto::core
