#pragma once

#include <map>
#include <string>

namespace ditto::core {

// Reader for the legacy Ditto language XML files (resources/Language/*.xml).
class LanguageCatalog {
public:
    bool loadFromFile(const std::string& path);
    bool loadFromXml(const std::string& xml);

    std::string translate(const std::string& englishText) const;
    const std::string& languageCode() const { return languageCode_; }
    size_t size() const { return entries_.size(); }

private:
    std::string languageCode_;
    std::map<std::string, std::string> entries_;
};

} // namespace ditto::core
