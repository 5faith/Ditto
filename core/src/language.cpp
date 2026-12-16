#include "ditto/core/language.h"

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace ditto::core {
namespace {

std::string ensureUtf8(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    size_t i = 0;
    while (i < value.size()) {
        unsigned char c = static_cast<unsigned char>(value[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
            continue;
        }
        size_t length = 0;
        if ((c & 0xE0) == 0xC0) length = 2;
        else if ((c & 0xF0) == 0xE0) length = 3;
        else if ((c & 0xF8) == 0xF0) length = 4;

        bool valid = length > 0 && i + length <= value.size();
        if (valid && length == 2 && c < 0xC2) valid = false; // overlong
        for (size_t k = 1; valid && k < length; ++k) {
            if ((static_cast<unsigned char>(value[i + k]) & 0xC0) != 0x80) valid = false;
        }
        if (valid) {
            out.append(value, i, length);
            i += length;
            continue;
        }
        // Legacy files declare UTF-8 but sometimes contain stray Latin-1 bytes.
        out.push_back(static_cast<char>(0xC0 | (c >> 6)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        ++i;
    }
    return out;
}

std::string unescapeXml(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '&') {
            size_t semi = value.find(';', i);
            if (semi != std::string::npos) {
                std::string entity = value.substr(i + 1, semi - i - 1);
                if (entity == "amp") { out.push_back('&'); i = semi; continue; }
                if (entity == "lt") { out.push_back('<'); i = semi; continue; }
                if (entity == "gt") { out.push_back('>'); i = semi; continue; }
                if (entity == "quot") { out.push_back('"'); i = semi; continue; }
                if (entity == "apos") { out.push_back('\''); i = semi; continue; }
                if (!entity.empty() && entity[0] == '#') {
                    try {
                        unsigned long code = 0;
                        if (entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X')) {
                            code = std::stoul(entity.substr(2), nullptr, 16);
                        } else {
                            code = std::stoul(entity.substr(1), nullptr, 10);
                        }
                        if (code < 0x80) {
                            out.push_back(static_cast<char>(code));
                        } else if (code < 0x800) {
                            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        } else if (code < 0x10000) {
                            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        }
                        i = semi;
                        continue;
                    } catch (...) {
                    }
                }
            }
        }
        out.push_back(value[i]);
    }
    return out;
}

} // namespace

bool LanguageCatalog::loadFromFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    bool ok = loadFromXml(ensureUtf8(ss.str()));
    if (ok && languageCode_.empty()) {
        // Some legacy language files omit the LanguageCode attribute and are
        // identified by their filename (e.g. Russian.xml, Ukrainian.xml).
        languageCode_ = std::filesystem::path(path).stem().string();
    }
    return ok;
}

bool LanguageCatalog::loadFromXml(const std::string& xml) {
    languageCode_.clear();
    entries_.clear();

    static const std::regex codeRegex("LanguageCode\\s*=\\s*\"([^\"]*)\"");
    std::smatch codeMatch;
    if (std::regex_search(xml, codeMatch, codeRegex)) {
        languageCode_ = codeMatch[1].str();
    }

    static const std::regex itemRegex("<Item\\b([^>]*)>([^<]*)</Item\\s*>");
    static const std::regex englishRegex("English_Text\\s*=\\s*\"([^\"]*)\"");
    for (auto it = std::sregex_iterator(xml.begin(), xml.end(), itemRegex);
         it != std::sregex_iterator(); ++it) {
        const std::smatch& match = *it;
        std::string attrs = match[1].str();
        std::string value = unescapeXml(match[2].str());
        if (value.empty()) {
            continue;
        }
        std::smatch english;
        if (std::regex_search(attrs, english, englishRegex)) {
            // Strip an accelerator suffix like "\tCtrl-F7" for lookup.
            std::string key = unescapeXml(english[1].str());
            size_t tab = key.find('\t');
            if (tab != std::string::npos) {
                key = key.substr(0, tab);
            }
            entries_[key] = value;
        }
    }
    return true;
}

std::string LanguageCatalog::translate(const std::string& englishText) const {
    auto it = entries_.find(englishText);
    return it == entries_.end() ? englishText : it->second;
}

} // namespace ditto::core
