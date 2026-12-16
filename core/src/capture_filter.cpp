#include "ditto/core/capture_filter.h"

#include <algorithm>
#include <cctype>

namespace ditto::core {
namespace {

std::string lower(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

std::string trim(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() && std::isspace(static_cast<unsigned char>(value[begin]))) ++begin;
    size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

std::vector<std::string> splitCsv(const std::string& csv) {
    std::vector<std::string> result;
    size_t start = 0;
    while (start <= csv.size()) {
        size_t comma = csv.find(',', start);
        std::string part = trim(csv.substr(start, comma == std::string::npos ? std::string::npos
                                                                               : comma - start));
        if (!part.empty()) {
            result.push_back(part);
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return result;
}

bool containsIgnoreCase(const std::vector<std::string>& values, const std::string& needle) {
    std::string loweredNeedle = lower(needle);
    for (const auto& value : values) {
        if (lower(value) == loweredNeedle) {
            return true;
        }
    }
    return false;
}

bool appIgnored(const std::vector<std::string>& ignoredApps, const std::string& sourceApp) {
    if (sourceApp.empty()) return false;
    std::string appLower = lower(sourceApp);
    for (const auto& ignored : ignoredApps) {
        std::string token = lower(ignored);
        if (!token.empty() && appLower.find(token) != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace

CaptureFilterOptions CaptureFilterOptions::fromConfigStrings(const std::string& ignoredFormatsCsv,
                                                             const std::string& ignoredAppsCsv,
                                                             int64_t maxBytes) {
    CaptureFilterOptions options;
    options.ignoredFormats = splitCsv(ignoredFormatsCsv);
    options.ignoredApps = splitCsv(ignoredAppsCsv);
    options.maxBytes = maxBytes > 0 ? maxBytes : 0;
    return options;
}

FormatMap applyCaptureFilter(const FormatMap& formats, const std::string& sourceApp,
                             const CaptureFilterOptions& options) {
    if (appIgnored(options.ignoredApps, sourceApp)) {
        return {};
    }
    FormatMap filtered;
    int64_t totalBytes = 0;
    for (const auto& [name, data] : formats) {
        if (containsIgnoreCase(options.ignoredFormats, name)) {
            continue;
        }
        totalBytes += static_cast<int64_t>(data.size());
        if (options.maxBytes > 0 && totalBytes > options.maxBytes) {
            return {};
        }
        filtered[name] = data;
    }
    return filtered;
}

} // namespace ditto::core
