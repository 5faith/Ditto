#pragma once

#include <string>
#include <vector>

#include "clip.h"

namespace ditto::core {

enum class SearchMode {
    Plain,
    Wildcard,
    Regex,
};

struct SearchOptions {
    std::string query;
    SearchMode mode = SearchMode::Plain;
    bool caseSensitive = false;
};

// Compiles the user query into a std::regex ECMAScript pattern. Used by the
// repository and reusable by the UI for highlighting/filter previews.
std::string buildSearchPattern(const SearchOptions& options);
bool matchesQuery(const std::string& haystack, const SearchOptions& options);

std::vector<Clip> filterClips(const std::vector<Clip>& clips, const SearchOptions& options);

} // namespace ditto::core
