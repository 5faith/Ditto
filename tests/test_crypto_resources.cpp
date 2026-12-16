#include "test_framework.h"

#include <filesystem>

#include "ditto/core/crypto.h"
#include "ditto/core/language.h"
#include "ditto/core/script.h"
#include "ditto/core/theme.h"

using namespace ditto::core;

TEST_CASE(crypto_roundtrip_and_integrity) {
    std::string message = "Ditto secret message 你好";
    std::vector<uint8_t> plain(message.begin(), message.end());

    auto cipher = Crypto::encrypt(plain, "correct horse battery staple");
    CHECK(cipher.size() > plain.size());
    auto decrypted = Crypto::decrypt(cipher, "correct horse battery staple");
    CHECK(decrypted == plain);

    CHECK_THROWS(Crypto::decrypt(cipher, "wrong password"));

    auto tampered = cipher;
    tampered.back() ^= 0xFF;
    CHECK_THROWS(Crypto::decrypt(tampered, "correct horse battery staple"));

    CHECK_EQ(Crypto::sha256Hex(std::string("abc")),
             std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK_EQ(Crypto::randomHex(8).size(), (size_t)16);
}

TEST_CASE(theme_xml_parsing) {
    std::string xml =
        "<Ditto_Theme_File Version=\"3\">"
        "<CaptionLeft>RGB(122, 150, 223)</CaptionLeft>"
        "<ListBoxSelectedBG>RGB(30, 116, 211)</ListBoxSelectedBG>"
        "<CaptionSize>18</CaptionSize>"
        "</Ditto_Theme_File>";
    Theme theme = Theme::fromXml(xml);
    CHECK_EQ(theme.get("CaptionSize"), std::string("18"));
    auto rgb = theme.rgb("ListBoxSelectedBG");
    REQUIRE(rgb.has_value());
    CHECK_EQ(std::get<0>(*rgb), 30);
    CHECK_EQ(std::get<1>(*rgb), 116);
    CHECK_EQ(std::get<2>(*rgb), 211);
    CHECK(!theme.rgb("Missing").has_value());

    std::string path = std::string(DITTO_TEST_RESOURCES) + "/Themes/Classic.xml";
    Theme classic = Theme::loadFromFile(path);
    CHECK(!classic.entries.empty());
    CHECK(classic.rgb("ListBoxSelectedBG").has_value());

    Theme dark = Theme::dark();
    CHECK(dark.rgb("ListBoxOddRowsBG").has_value());
    Theme darkFile = Theme::loadFromFile(std::string(DITTO_TEST_RESOURCES) + "/Themes/Dark.xml");
    CHECK(darkFile.rgb("ListBoxSelectedBG").has_value());
}

TEST_CASE(language_xml_parsing) {
    std::string path = std::string(DITTO_TEST_RESOURCES) + "/Language/Chinese Simplified.xml";
    LanguageCatalog catalog;
    REQUIRE(catalog.loadFromFile(path));
    CHECK_EQ(catalog.languageCode(), std::string("CHN"));
    CHECK(catalog.size() > 100);
    CHECK_EQ(catalog.translate("Groups"), std::string("组"));
    CHECK_EQ(catalog.translate("Untranslated Key"), std::string("Untranslated Key"));

    std::string inlineXml =
        "<Ditto_Language_File LanguageCode=\"TST\">"
        "<Ditto_Right_Click_Menu><Item English_Text=\"Paste\tCtrl-V\" ID=\"1\">粘贴</Item>"
        "</Ditto_Right_Click_Menu></Ditto_Language_File>";
    LanguageCatalog inlineCatalog;
    REQUIRE(inlineCatalog.loadFromXml(inlineXml));
    CHECK_EQ(inlineCatalog.languageCode(), std::string("TST"));
    CHECK_EQ(inlineCatalog.translate("Paste"), std::string("粘贴"));
}

TEST_CASE(all_bundled_language_and_theme_files_parse) {
    namespace fs = std::filesystem;
    const fs::path resources(DITTO_TEST_RESOURCES);

    int themeCount = 0;
    for (const auto& entry : fs::directory_iterator(resources / "Themes")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".xml") continue;
        Theme theme = Theme::loadFromFile(entry.path().string());
        CHECK(!theme.entries.empty());
        ++themeCount;
    }
    CHECK(themeCount >= 12);

    int languageCount = 0;
    for (const auto& entry : fs::directory_iterator(resources / "Language")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".xml") continue;
        LanguageCatalog catalog;
        bool loaded = catalog.loadFromFile(entry.path().string());
        CHECK(loaded);
        CHECK(!catalog.languageCode().empty());
        if (entry.path().filename() != "English.xml") {
            CHECK(catalog.size() > 0);
        }
        ++languageCount;
    }
    CHECK(languageCount >= 30);
}

TEST_CASE(chaiscript_on_copy_hook) {
    ScriptEngine engine;
    CHECK_EQ(engine.transform(builtinTrimScript(), "  hello  "), std::string("hello"));
    CHECK_EQ(engine.transform(builtinUppercaseScript(), "hello"), std::string("HELLO"));
    CHECK_EQ(engine.transform(builtinLowercaseScript(), "HELLO"), std::string("hello"));
    CHECK_EQ(engine.transform("text = dittoReplaceAll(text, \"a\", \"b\");", "banana"),
             std::string("bbnbnb"));
    CHECK_EQ(engine.transform("text = text + \"!\";", "hi"), std::string("hi!"));
    CHECK_THROWS(engine.transform("this is not valid chaiscript @@", "x"));
}
