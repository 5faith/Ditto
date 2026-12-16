#include "ditto/core/clip_format.h"

#include <algorithm>
#include <cstring>

namespace ditto::core {
namespace {

constexpr uint32_t kDropFilesHeaderSize = 20;

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string bytesToString(const std::vector<uint8_t>& data) {
    std::string s(reinterpret_cast<const char*>(data.data()), data.size());
    while (!s.empty() && s.back() == '\0') {
        s.pop_back();
    }
    return s;
}

std::vector<uint8_t> stringToBytes(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

// Decode UTF-16LE code units from raw bytes. Stops at the first NUL code unit
// when stopAtNul is true.
std::string utf16UnitsToUtf8(const uint8_t* data, size_t byteLen, bool stopAtNul) {
    std::string out;
    size_t units = byteLen / 2;
    for (size_t i = 0; i < units; ++i) {
        uint16_t u = static_cast<uint16_t>(data[i * 2]) |
                     (static_cast<uint16_t>(data[i * 2 + 1]) << 8);
        if (u == 0) {
            if (stopAtNul) {
                break;
            }
            continue;
        }
        if (u >= 0xD800 && u <= 0xDBFF && i + 1 < units) {
            uint16_t low = static_cast<uint16_t>(data[(i + 1) * 2]) |
                           (static_cast<uint16_t>(data[(i + 1) * 2 + 1]) << 8);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                uint32_t cp = 0x10000 + ((static_cast<uint32_t>(u - 0xD800) << 10) |
                                         static_cast<uint32_t>(low - 0xDC00));
                appendUtf8(out, cp);
                ++i;
                continue;
            }
        }
        appendUtf8(out, u);
    }
    return out;
}

std::vector<std::string> decodeFileList(const std::vector<uint8_t>& data) {
    std::vector<std::string> files;
    if (data.empty()) {
        return files;
    }

    size_t offset = 0;
    size_t byteLen = data.size();
    // Windows DROPFILES structure: pFiles (4), pt (8), fNC (4), fWide (4).
    if (data.size() >= kDropFilesHeaderSize) {
        uint32_t pFiles = 0;
        int32_t fWide = 0;
        std::memcpy(&pFiles, data.data(), 4);
        std::memcpy(&fWide, data.data() + 16, 4);
        if (pFiles == kDropFilesHeaderSize && fWide != 0 && pFiles < data.size()) {
            offset = pFiles;
        }
    }

    // Remaining data is a double-NUL terminated list of UTF-16LE paths.
    size_t pos = offset;
    while (pos + 1 < byteLen) {
        size_t start = pos;
        size_t units = 0;
        while (pos + 1 < byteLen) {
            uint16_t u = static_cast<uint16_t>(data[pos]) |
                         (static_cast<uint16_t>(data[pos + 1]) << 8);
            pos += 2;
            if (u == 0) {
                break;
            }
            ++units;
        }
        if (units == 0) {
            break;
        }
        std::string path = utf16UnitsToUtf8(data.data() + start, units * 2, true);
        if (!path.empty()) {
            files.push_back(path);
        }
    }
    return files;
}

std::vector<uint8_t> encodeFileList(const std::vector<std::string>& files) {
    std::vector<uint8_t> out(kDropFilesHeaderSize, 0);
    uint32_t pFiles = kDropFilesHeaderSize;
    int32_t fWide = 1;
    std::memcpy(out.data(), &pFiles, 4);
    std::memcpy(out.data() + 16, &fWide, 4);
    for (const auto& file : files) {
        auto encoded = utf8ToUtf16le(file);
        out.insert(out.end(), encoded.begin(), encoded.end());
        out.push_back(0);
        out.push_back(0);
    }
    out.push_back(0);
    out.push_back(0);
    return out;
}

} // namespace

FormatKind classifyFormat(const std::string& format) {
    if (format == kFormatUnicodeText) return FormatKind::UnicodeText;
    if (format == kFormatText) return FormatKind::Text;
    if (format == kFormatHtml) return FormatKind::Html;
    if (format == kFormatRtf) return FormatKind::Rtf;
    if (format == kFormatDib || format == kFormatPng || format == "image/png" ||
        format == "image/bmp" || format == "image/tiff" || format == "TIFF") {
        return FormatKind::Image;
    }
    if (format == kFormatHdrop || format == "text/uri-list") return FormatKind::FileList;
    return FormatKind::Custom;
}

std::string utf16leToUtf8(const std::vector<uint8_t>& bytes) {
    return utf16UnitsToUtf8(bytes.data(), bytes.size(), true);
}

std::vector<uint8_t> utf8ToUtf16le(const std::string& text) {
    std::vector<uint8_t> out;
    out.reserve(text.size() * 2);
    size_t i = 0;
    while (i < text.size()) {
        uint8_t c = static_cast<uint8_t>(text[i]);
        uint32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else {
            cp = 0xFFFD;
        }
        ++i;
        for (size_t k = 0; k < extra && i < text.size(); ++k, ++i) {
            uint8_t cc = static_cast<uint8_t>(text[i]);
            if ((cc & 0xC0) != 0x80) {
                cp = 0xFFFD;
                break;
            }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<uint8_t>(cp & 0xFF));
            out.push_back(static_cast<uint8_t>((cp >> 8) & 0xFF));
        } else {
            cp -= 0x10000;
            uint16_t high = static_cast<uint16_t>(0xD800 + (cp >> 10));
            uint16_t low = static_cast<uint16_t>(0xDC00 + (cp & 0x3FF));
            out.push_back(static_cast<uint8_t>(high & 0xFF));
            out.push_back(static_cast<uint8_t>(high >> 8));
            out.push_back(static_cast<uint8_t>(low & 0xFF));
            out.push_back(static_cast<uint8_t>(low >> 8));
        }
    }
    return out;
}

bool ClipContent::empty() const {
    return text.empty() && html.empty() && rtf.empty() && imageData.empty() &&
           files.empty() && customFormats.empty();
}

ClipContent formatMapToContent(const FormatMap& formats) {
    ClipContent content;

    auto it = formats.find(kFormatUnicodeText);
    if (it != formats.end()) {
        content.text = utf16leToUtf8(it->second);
    }
    if (content.text.empty()) {
        it = formats.find(kFormatText);
        if (it != formats.end()) {
            content.text = bytesToString(it->second);
        }
    }
    if (it == formats.end()) {
        // Some Linux/macOS backends expose UTF-8 text under MIME-like names.
        for (const char* name : {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING"}) {
            auto found = formats.find(name);
            if (found != formats.end()) {
                content.text = bytesToString(found->second);
                break;
            }
        }
    }

    it = formats.find(kFormatHtml);
    if (it == formats.end()) it = formats.find("text/html");
    if (it != formats.end()) {
        content.html = bytesToString(it->second);
    }

    it = formats.find(kFormatRtf);
    if (it == formats.end()) it = formats.find("text/rtf");
    if (it != formats.end()) {
        content.rtf = bytesToString(it->second);
    }

    for (const auto& [name, data] : formats) {
        FormatKind kind = classifyFormat(name);
        if (kind == FormatKind::Image) {
            if (content.imageData.empty() || name == kFormatPng) {
                content.imageFormat = name;
                content.imageData = data;
            }
        } else if (kind == FormatKind::FileList) {
            if (name == kFormatHdrop || content.files.empty()) {
                content.files = decodeFileList(data);
            }
        } else if (kind == FormatKind::Custom) {
            content.customFormats[name] = data;
        }
    }

    return content;
}

FormatMap contentToFormatMap(const ClipContent& content) {
    FormatMap formats;
    if (!content.text.empty()) {
        formats[kFormatUnicodeText] = utf8ToUtf16le(content.text);
    }
    if (!content.html.empty()) {
        formats[kFormatHtml] = stringToBytes(content.html);
    }
    if (!content.rtf.empty()) {
        formats[kFormatRtf] = stringToBytes(content.rtf);
    }
    if (!content.imageData.empty()) {
        std::string name = content.imageFormat.empty() ? kFormatPng : content.imageFormat;
        formats[name] = content.imageData;
    }
    if (!content.files.empty()) {
        formats[kFormatHdrop] = encodeFileList(content.files);
    }
    for (const auto& [name, data] : content.customFormats) {
        if (formats.find(name) == formats.end()) {
            formats[name] = data;
        }
    }
    return formats;
}

std::string contentPreview(const ClipContent& content) {
    if (!content.text.empty()) {
        return content.text;
    }
    if (!content.files.empty()) {
        std::string joined;
        for (size_t i = 0; i < content.files.size(); ++i) {
            if (i) joined += "\n";
            joined += content.files[i];
        }
        return joined;
    }
    if (!content.html.empty()) return "[HTML]";
    if (!content.rtf.empty()) return "[RTF]";
    if (!content.imageData.empty()) return "[Image]";
    if (!content.customFormats.empty()) {
        return "[" + content.customFormats.begin()->first + "]";
    }
    return {};
}

uint32_t crc32Of(const void* data, size_t len) {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        initialized = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < len; ++i) {
        crc = table[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

uint32_t crc32Of(const std::string& text) {
    return crc32Of(text.data(), text.size());
}

} // namespace ditto::core
