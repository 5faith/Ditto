#include "test_framework.h"

#include "ditto/core/config.h"
#include "ditto/core/search.h"

using namespace ditto::core;

TEST_CASE(config_load_save_roundtrip) {
    auto dir = ditto::test::uniqueTempDir("ditto-config");
    std::string path = (dir / "Ditto.ini").string();

    ConfigStore config(path);
    CHECK_EQ(config.getString("General", "Missing", "fallback"), std::string("fallback"));
    CHECK_EQ(config.getInt("General", "MaxClips", 7), 7);
    CHECK_EQ(config.getBool("QuickPaste", "AutoPaste", true), true);

    config.setString("General", "Language", "Chinese Simplified");
    config.setInt("General", "MaxClips", 500);
    config.setBool("QuickPaste", "AutoPaste", false);
    config.setDouble("Window", "Opacity", 0.75);
    config.save();

    ConfigStore reloaded(path);
    CHECK_EQ(reloaded.getString("General", "Language"), std::string("Chinese Simplified"));
    CHECK_EQ(reloaded.getInt("General", "MaxClips"), 500);
    CHECK_EQ(reloaded.getBool("QuickPaste", "AutoPaste", true), false);
    CHECK(reloaded.getDouble("Window", "Opacity") > 0.74 && reloaded.getDouble("Window", "Opacity") < 0.76);
    CHECK(reloaded.has("General", "Language"));
    CHECK(reloaded.remove("General", "Language"));
    CHECK(!reloaded.has("General", "Language"));
}

TEST_CASE(search_plain_wildcard_regex) {
    Clip a;
    a.text = "Hello World";
    Clip b;
    b.text = "clipboard manager";
    Clip c;
    c.text = "HELLO again";
    std::vector<Clip> clips{a, b, c};

    SearchOptions plain;
    plain.query = "hello";
    CHECK_EQ(filterClips(clips, plain).size(), (size_t)2);

    plain.query = "Hello";
    plain.caseSensitive = true;
    CHECK_EQ(filterClips(clips, plain).size(), (size_t)1);
    plain.query = "hello";
    CHECK_EQ(filterClips(clips, plain).size(), (size_t)0);

    SearchOptions wildcard;
    wildcard.query = "clip*m?nager";
    wildcard.mode = SearchMode::Wildcard;
    CHECK_EQ(filterClips(clips, wildcard).size(), (size_t)1);

    SearchOptions regex;
    regex.query = "^HELLO";
    regex.mode = SearchMode::Regex;
    regex.caseSensitive = true;
    CHECK_EQ(filterClips(clips, regex).size(), (size_t)1);

    SearchOptions invalid;
    invalid.query = "(";
    invalid.mode = SearchMode::Regex;
    CHECK_THROWS(matchesQuery(a.text, invalid));
}
