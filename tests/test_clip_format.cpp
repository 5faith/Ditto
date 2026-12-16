#include "test_framework.h"

#include "ditto/core/capture_filter.h"
#include "ditto/core/clip_format.h"
#include "ditto/core/qr.h"

using namespace ditto::core;

TEST_CASE(utf16_roundtrip) {
    const std::string text = "Hello \xE4\xB8\x96\xE7\x95\x8C \xF0\x9F\x98\x80";
    auto encoded = utf8ToUtf16le(text);
    CHECK_EQ(encoded.size(), (size_t)22);
    CHECK_EQ(utf16leToUtf8(encoded), text);
}

TEST_CASE(format_map_roundtrip) {
    ClipContent content;
    content.text = "clip text";
    content.html = "<b>clip</b>";
    content.rtf = "{\\rtf1 clip}";
    content.imageFormat = kFormatPng;
    content.imageData = {0x89, 'P', 'N', 'G', 1, 2, 3};
    content.files = {"/tmp/a.txt", "/tmp/b 中文.txt"};
    content.customFormats["MyCustomFormat"] = {1, 2, 3, 4};

    auto formats = contentToFormatMap(content);
    CHECK(formats.count(kFormatUnicodeText) == 1);
    CHECK(formats.count(kFormatHtml) == 1);
    CHECK(formats.count(kFormatRtf) == 1);
    CHECK(formats.count(kFormatPng) == 1);
    CHECK(formats.count(kFormatHdrop) == 1);
    CHECK(formats.count("MyCustomFormat") == 1);

    auto decoded = formatMapToContent(formats);
    CHECK_EQ(decoded.text, content.text);
    CHECK_EQ(decoded.html, content.html);
    CHECK_EQ(decoded.rtf, content.rtf);
    CHECK_EQ(decoded.imageFormat, content.imageFormat);
    CHECK(decoded.imageData == content.imageData);
    CHECK(decoded.files == content.files);
    CHECK(decoded.customFormats["MyCustomFormat"] == content.customFormats["MyCustomFormat"]);
}

TEST_CASE(preview_fallbacks) {
    ClipContent content;
    CHECK(contentPreview(content).empty());
    content.files = {"a", "b"};
    CHECK_EQ(contentPreview(content), std::string("a\nb"));
    content.files.clear();
    content.imageData = {1};
    CHECK_EQ(contentPreview(content), std::string("[Image]"));
    content.imageData.clear();
    content.customFormats["Foo"] = {1};
    CHECK_EQ(contentPreview(content), std::string("[Foo]"));
}

TEST_CASE(crc32_known_values) {
    CHECK_EQ(crc32Of(std::string("123456789")), 0xCBF43926u);
    CHECK_EQ(crc32Of(std::string("")), 0u);
}

TEST_CASE(classify_formats) {
    CHECK(classifyFormat(kFormatUnicodeText) == FormatKind::UnicodeText);
    CHECK(classifyFormat(kFormatHtml) == FormatKind::Html);
    CHECK(classifyFormat(kFormatRtf) == FormatKind::Rtf);
    CHECK(classifyFormat(kFormatPng) == FormatKind::Image);
    CHECK(classifyFormat(kFormatHdrop) == FormatKind::FileList);
    CHECK(classifyFormat("X-Custom") == FormatKind::Custom);
}

TEST_CASE(capture_filter_formats_apps_and_size) {
    FormatMap formats;
    formats[kFormatUnicodeText] = utf8ToUtf16le("hello");
    formats[kFormatHtml] = {'<', 'b', '>', 'h', 'i', '<', '/', 'b', '>'};

    CaptureFilterOptions options;
    options.ignoredFormats = {"HTML Format"};
    auto filtered = applyCaptureFilter(formats, "Editor", options);
    CHECK_EQ(filtered.size(), (size_t)1);
    CHECK(filtered.count(kFormatUnicodeText) == 1);

    CaptureFilterOptions appFilter;
    appFilter.ignoredApps = {"keepass"};
    CHECK(applyCaptureFilter(formats, "KeePassXC", appFilter).empty());
    CHECK_EQ(applyCaptureFilter(formats, "TextEditor", appFilter).size(), (size_t)2);

    CaptureFilterOptions sizeFilter;
    sizeFilter.maxBytes = 4;
    CHECK(applyCaptureFilter(formats, "Editor", sizeFilter).empty());

    auto parsed = CaptureFilterOptions::fromConfigStrings(" HTML Format , CF_DIB ", "AppA, AppB ", 100);
    CHECK_EQ(parsed.ignoredFormats.size(), (size_t)2);
    CHECK_EQ(parsed.ignoredApps.size(), (size_t)2);
    CHECK_EQ(parsed.maxBytes, (int64_t)100);
}

TEST_CASE(qr_code_generation) {
    QrMatrix matrix = generateQrCode("Ditto clipboard");
    CHECK(matrix.size >= 21);
    CHECK_EQ(matrix.modules.size(), (size_t)(matrix.size * matrix.size));
    // Top-left finder pattern: 7x7 dark border, white ring, 3x3 dark center.
    CHECK(matrix.at(0, 0));
    CHECK(matrix.at(6, 0));
    CHECK(matrix.at(0, 6));
    CHECK(!matrix.at(1, 1));
    CHECK(matrix.at(3, 3));
    CHECK_THROWS(generateQrCode(""));
}
