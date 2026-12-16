#include "ditto/core/search.h"

#include <regex>

#include "ditto/core/error.h"

namespace ditto::core {
namespace {

bool isRegexMeta(char c) {
    switch (c) {
        case '.': case '^': case '$': case '|': case '(': case ')':
        case '[': case ']': case '{': case '}': case '*': case '+':
        case '?': case '\\':
            return true;
        default:
            return false;
    }
}

} // namespace

std::string buildSearchPattern(const SearchOptions& options) {
    if (options.mode == SearchMode::Regex) {
        return options.query;
    }
    std::string out;
    out.reserve(options.query.size() * 2);
    if (options.mode == SearchMode::Wildcard) {
        for (char c : options.query) {
            if (c == '*') {
                out += ".*";
            } else if (c == '?') {
                out += '.';
            } else {
                if (isRegexMeta(c)) out.push_back('\\');
                out.push_back(c);
            }
        }
    } else {
        for (char c : options.query) {
            if (isRegexMeta(c)) out.push_back('\\');
            out.push_back(c);
        }
    }
    return out;
}

bool matchesQuery(const std::string& haystack, const SearchOptions& options) {
    if (options.query.empty()) {
        return true;
    }
    std::string pattern = buildSearchPattern(options);
    try {
        std::regex::flag_type flags = std::regex::ECMAScript;
        if (!options.caseSensitive) {
            flags |= std::regex::icase;
        }
        std::regex re(pattern, flags);
        return std::regex_search(haystack, re);
    } catch (const std::regex_error& e) {
        throw DittoError(std::string("Invalid search pattern: ") + e.what());
    }
}

std::vector<Clip> filterClips(const std::vector<Clip>& clips, const SearchOptions& options) {
    if (options.query.empty()) {
        return clips;
    }
    std::vector<Clip> result;
    for (const auto& clip : clips) {
        if (matchesQuery(clip.text, options) ||
            (!clip.quickPasteText.empty() && clip.quickPasteText != clip.text &&
             matchesQuery(clip.quickPasteText, options))) {
            result.push_back(clip);
        }
    }
    return result;
}

} // namespace ditto::core
