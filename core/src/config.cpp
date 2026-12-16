#include "ditto/core/config.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "ditto/core/error.h"

namespace ditto::core {
namespace {

std::string trim(const std::string& s) {
    size_t begin = 0;
    while (begin < s.size() && std::isspace(static_cast<unsigned char>(s[begin]))) {
        ++begin;
    }
    size_t end = s.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(begin, end - begin);
}

std::string lowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

} // namespace

ConfigStore::ConfigStore(const std::string& path) {
    load(path);
}

void ConfigStore::load(const std::string& path) {
    path_ = path;
    data_.clear();
    dirty_ = false;
    if (path.empty()) {
        return;
    }
    std::ifstream in(path);
    if (!in) {
        return;
    }
    std::string section = "General";
    std::string line;
    while (std::getline(in, line)) {
        // Strip UTF-8 BOM on first line.
        if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));
        if (!key.empty()) {
            data_[section][key] = value;
        }
    }
}

void ConfigStore::save() const {
    if (!path_.empty()) {
        saveAs(path_);
    }
}

void ConfigStore::saveAs(const std::string& path) const {
    try {
        auto parent = std::filesystem::path(path).parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent);
        }
    } catch (const std::exception& e) {
        throw DittoError(std::string("Failed to create config directory: ") + e.what());
    }
    std::ofstream out(path, std::ios::trunc);
    if (!out) {
        throw DittoError("Failed to write config file: " + path);
    }
    for (const auto& [section, values] : data_) {
        out << "[" << section << "]\n";
        for (const auto& [key, value] : values) {
            out << key << "=" << value << "\n";
        }
        out << "\n";
    }
    dirty_ = false;
}

std::string ConfigStore::getString(const std::string& section, const std::string& key,
                                   const std::string& fallback) const {
    auto sec = data_.find(section);
    if (sec == data_.end()) {
        return fallback;
    }
    auto it = sec->second.find(key);
    if (it == sec->second.end()) {
        return fallback;
    }
    return it->second;
}

int ConfigStore::getInt(const std::string& section, const std::string& key, int fallback) const {
    std::string value = getString(section, key);
    if (value.empty()) {
        return fallback;
    }
    try {
        return std::stoi(value);
    } catch (...) {
        return fallback;
    }
}

double ConfigStore::getDouble(const std::string& section, const std::string& key, double fallback) const {
    std::string value = getString(section, key);
    if (value.empty()) {
        return fallback;
    }
    try {
        return std::stod(value);
    } catch (...) {
        return fallback;
    }
}

bool ConfigStore::getBool(const std::string& section, const std::string& key, bool fallback) const {
    std::string value = lowerAscii(getString(section, key));
    if (value.empty()) {
        return fallback;
    }
    if (value == "1" || value == "true" || value == "yes" || value == "on") {
        return true;
    }
    if (value == "0" || value == "false" || value == "no" || value == "off") {
        return false;
    }
    return fallback;
}

void ConfigStore::setString(const std::string& section, const std::string& key, const std::string& value) {
    if (data_[section][key] != value) {
        data_[section][key] = value;
        dirty_ = true;
    }
}

void ConfigStore::setInt(const std::string& section, const std::string& key, int value) {
    setString(section, key, std::to_string(value));
}

void ConfigStore::setDouble(const std::string& section, const std::string& key, double value) {
    std::ostringstream ss;
    ss << value;
    setString(section, key, ss.str());
}

void ConfigStore::setBool(const std::string& section, const std::string& key, bool value) {
    setString(section, key, value ? "1" : "0");
}

bool ConfigStore::remove(const std::string& section, const std::string& key) {
    auto sec = data_.find(section);
    if (sec == data_.end()) {
        return false;
    }
    if (sec->second.erase(key) > 0) {
        dirty_ = true;
        return true;
    }
    return false;
}

bool ConfigStore::has(const std::string& section, const std::string& key) const {
    auto sec = data_.find(section);
    return sec != data_.end() && sec->second.find(key) != sec->second.end();
}

} // namespace ditto::core
