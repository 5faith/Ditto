#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ditto::core {

// Canonical clipboard format names. The textual ones match the names stored by
// the legacy Windows database so existing Ditto databases stay readable.
inline constexpr const char* kFormatUnicodeText = "CF_UNICODETEXT";
inline constexpr const char* kFormatText = "CF_TEXT";
inline constexpr const char* kFormatHtml = "HTML Format";
inline constexpr const char* kFormatRtf = "Rich Text Format";
inline constexpr const char* kFormatDib = "CF_DIB";
inline constexpr const char* kFormatPng = "PNG";
inline constexpr const char* kFormatHdrop = "CF_HDROP";

using FormatMap = std::map<std::string, std::vector<uint8_t>>;

enum class FormatKind {
    UnicodeText,
    Text,
    Html,
    Rtf,
    Image,
    FileList,
    Custom,
};

FormatKind classifyFormat(const std::string& format);

struct ClipContent {
    std::string text;
    std::string html;
    std::string rtf;
    std::string imageFormat;
    std::vector<uint8_t> imageData;
    std::vector<std::string> files;
    std::map<std::string, std::vector<uint8_t>> customFormats;

    bool empty() const;
};

// UTF-8 <-> UTF-16LE helpers shared by all platform backends.
std::string utf16leToUtf8(const std::vector<uint8_t>& bytes);
std::vector<uint8_t> utf8ToUtf16le(const std::string& text);

// Convert between the raw clipboard format map (what the OS clipboard holds)
// and the structured content model used by the UI and search.
ClipContent formatMapToContent(const FormatMap& formats);
FormatMap contentToFormatMap(const ClipContent& content);

// Display label used when the clip has no plain text (image, files, ...).
std::string contentPreview(const ClipContent& content);

// CRC-32 (IEEE) used for clip de-duplication and legacy Main.CRC compatibility.
uint32_t crc32Of(const void* data, size_t len);
uint32_t crc32Of(const std::string& text);

} // namespace ditto::core
