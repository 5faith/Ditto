#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "clip_format.h"

namespace ditto::core {

struct ClipFormat {
    std::string name;
    std::vector<uint8_t> data;
};

inline bool operator==(const ClipFormat& a, const ClipFormat& b) {
    return a.name == b.name && a.data == b.data;
}

struct Clip {
    int64_t id = 0;
    int64_t date = 0; // epoch milliseconds
    std::string text; // display / search text
    std::string quickPasteText;
    int64_t shortcut = 0;
    bool dontAutoDelete = false;
    uint32_t crc = 0;
    bool isGroup = false;
    int64_t parentId = 0;
    double clipOrder = 0;
    double clipGroupOrder = 0;
    double stickyClipOrder = 0;
    double stickyClipGroupOrder = 0;
    int64_t globalShortcut = 0;
    int64_t lastPasteDate = 0;
    int64_t moveToGroupShortcut = 0;
    int64_t globalMoveToGroupShortcut = 0;
    std::vector<ClipFormat> formats;

    bool pinned() const { return stickyClipOrder != 0.0 || stickyClipGroupOrder != 0.0; }
};

} // namespace ditto::core
