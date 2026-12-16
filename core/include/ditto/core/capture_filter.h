#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "clip_format.h"

namespace ditto::core {

struct CaptureFilterOptions {
    std::vector<std::string> ignoredFormats;
    std::vector<std::string> ignoredApps;
    int64_t maxBytes = 0; // 0 = unlimited

    static CaptureFilterOptions fromConfigStrings(const std::string& ignoredFormatsCsv,
                                                  const std::string& ignoredAppsCsv,
                                                  int64_t maxBytes);
};

// Returns the clipboard formats that should be captured. Returns an empty map
// when the source app is ignored, all formats are ignored or maxBytes is exceeded.
FormatMap applyCaptureFilter(const FormatMap& formats, const std::string& sourceApp,
                             const CaptureFilterOptions& options);

} // namespace ditto::core
