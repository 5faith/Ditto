#include "test_framework.h"

#include "ditto/core/clip_repository.h"
#include "ditto/core/database.h"

#include <thread>

using namespace ditto::core;

namespace {

FormatMap textFormats(const std::string& text) {
    ClipContent content;
    content.text = text;
    return contentToFormatMap(content);
}

} // namespace

TEST_CASE(repository_schema_and_legacy_compat) {
    auto dir = ditto::test::uniqueTempDir("ditto-repo");
    ClipRepository repo((dir / "Ditto.db").string());

    Database& db = repo.database();
    Statement tables(db, "SELECT name FROM sqlite_master WHERE type='table' ORDER BY name");
    std::vector<std::string> names;
    while (tables.step()) {
        names.push_back(tables.columnText(0));
    }
    auto hasTable = [&](const std::string& name) {
        for (const auto& n : names) if (n == name) return true;
        return false;
    };
    CHECK(hasTable("Main"));
    CHECK(hasTable("Data"));
    CHECK(hasTable("Types"));
    CHECK(hasTable("CopyBuffers"));
    CHECK(hasTable("MainDeletes"));

    // Insert a clip exactly like a legacy Windows database would: UTF-16LE bytes
    // in Data and the row in Main.
    db.exec("INSERT INTO Main(lID, lDate, mText, bIsGroup, lParentID, clipOrder) "
            "VALUES(42, 1700000000000, 'legacy text', 0, 0, 1700000000000)");
    Statement insert(db, "INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)");
    insert.bind(1, 42);
    insert.bind(2, std::string(kFormatUnicodeText));
    insert.bind(3, utf8ToUtf16le("legacy text"));
    insert.step();

    auto legacy = repo.clipById(42);
    REQUIRE(legacy.has_value());
    CHECK_EQ(legacy->text, std::string("legacy text"));
    CHECK_EQ(legacy->date, (int64_t)1700000000000LL);
    CHECK_EQ(legacy->formats.size(), (size_t)1);

    // Legacy group, grouped clip, HTML format and copy buffer row.
    db.exec("INSERT INTO Main(lID, lDate, mText, bIsGroup, lParentID, clipOrder) "
            "VALUES(100, 1700000000001, 'Legacy Group', 1, 0, 1700000000001)");
    db.exec("INSERT INTO Main(lID, lDate, mText, bIsGroup, lParentID, clipOrder) "
            "VALUES(43, 1700000000002, 'grouped legacy', 0, 100, 1700000000002)");
    Statement groupData(db, "INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)");
    groupData.bind(1, 43);
    groupData.bind(2, std::string(kFormatUnicodeText));
    groupData.bind(3, utf8ToUtf16le("grouped legacy"));
    groupData.step();
    db.exec("INSERT INTO CopyBuffers(lClipID, lCopyBuffer) VALUES(42, 3)");

    auto grouped = repo.clipById(43);
    REQUIRE(grouped.has_value());
    CHECK_EQ(grouped->parentId, (int64_t)100);
    CHECK_EQ(grouped->text, std::string("grouped legacy"));
    auto buffered = repo.clipsInCopyBuffer(3);
    REQUIRE(buffered.size() == (size_t)1);
    CHECK_EQ(buffered.front().id, (int64_t)42);

    // Delete fires the legacy triggers and cleans up Data and CopyBuffers rows.
    CHECK(repo.deleteClipWithData(42));
    Statement count(db, "SELECT COUNT(*) FROM Data WHERE lParentID = 42");
    REQUIRE(count.step());
    CHECK_EQ(count.columnInt(0), 0);
    Statement bufferCount(db, "SELECT COUNT(*) FROM CopyBuffers WHERE lClipID = 42");
    REQUIRE(bufferCount.step());
    CHECK_EQ(bufferCount.columnInt(0), 0);
}

TEST_CASE(repository_add_dedupe_and_pin) {
    auto dir = ditto::test::uniqueTempDir("ditto-repo");
    ClipRepository repo((dir / "Ditto.db").string());

    int64_t id1 = repo.addContent(textFormats("first"), 0, true);
    int64_t id2 = repo.addContent(textFormats("second"), 0, true);
    CHECK(id1 > 0 && id2 > id1);
    CHECK_EQ(repo.countClips(false), 2);

    // Duplicate content dedupes to the original row and bumps its date.
    int64_t dup = repo.addContent(textFormats("first"), 0, true);
    CHECK_EQ(dup, id1);
    CHECK_EQ(repo.countClips(false), 2);

    // Dedupe disabled inserts a new row.
    int64_t noDedupe = repo.addContent(textFormats("first"), 0, false);
    CHECK(noDedupe != id1);
    CHECK_EQ(repo.countClips(false), 3);

    CHECK(repo.setPinned(id1, true));
    auto clips = repo.clips(ClipFilter{-1, false, 0});
    REQUIRE(!clips.empty());
    CHECK_EQ(clips.front().id, id1);
    CHECK(clips.front().pinned());

    CHECK(repo.setPinned(id1, false));
    clips = repo.clips(ClipFilter{-1, false, 0});
    CHECK(!clips.front().pinned());
}

TEST_CASE(repository_search_groups_copybuffers) {
    auto dir = ditto::test::uniqueTempDir("ditto-repo");
    ClipRepository repo((dir / "Ditto.db").string());

    int64_t a = repo.addContent(textFormats("alpha note"), 0, true);
    int64_t b = repo.addContent(textFormats("beta image"), 0, true);
    int64_t groupId = repo.createGroup("Work", 0);
    CHECK(groupId > 0);
    CHECK(repo.moveClipToGroup(a, groupId));

    auto all = repo.clips(ClipFilter{-1, false, 0});
    CHECK_EQ(all.size(), (size_t)2);
    auto inGroup = repo.clips(ClipFilter{groupId, false, 0});
    CHECK_EQ(inGroup.size(), (size_t)1);
    CHECK_EQ(inGroup.front().id, a);
    auto groups = repo.clips(ClipFilter{-1, true, 0});
    bool groupSeen = false;
    for (const auto& c : groups) {
        if (c.isGroup && c.id == groupId && c.text == "Work") groupSeen = true;
    }
    CHECK(groupSeen);
    CHECK(repo.renameGroup(groupId, "Personal"));
    CHECK_EQ(repo.clipById(groupId)->text, std::string("Personal"));

    SearchOptions options;
    options.query = "alpha";
    auto found = repo.search(options);
    CHECK_EQ(found.size(), (size_t)1);
    CHECK_EQ(found.front().id, a);

    CHECK(repo.assignCopyBuffer(2, b));
    auto buffers = repo.clipsInCopyBuffer(2);
    CHECK_EQ(buffers.size(), (size_t)1);
    CHECK_EQ(buffers.front().id, b);
    auto buffersOf = repo.copyBufferOf(b);
    CHECK_EQ(buffersOf.size(), (size_t)1);
    CHECK_EQ(buffersOf.front(), 2);
    CHECK(repo.removeFromCopyBuffer(2, b));
    CHECK(repo.clipsInCopyBuffer(2).empty());

    CHECK(repo.markPasted(b));
    CHECK(repo.clipById(b)->lastPasteDate > 0);

    RepositoryStats stats = repo.stats();
    CHECK_EQ(stats.clipCount, 2);
    CHECK_EQ(stats.groupCount, 1);
    CHECK(stats.formatBytes > 0);
    CHECK(stats.oldestDate > 0);
    CHECK(stats.newestDate >= stats.oldestDate);

    CHECK(repo.deleteAllClips() >= 2);
    CHECK_EQ(repo.countClips(false), 0);
}

TEST_CASE(repository_prune_limits) {
    auto dir = ditto::test::uniqueTempDir("ditto-repo");
    ClipRepository repo((dir / "Ditto.db").string());

    auto makeClip = [](const std::string& text, int64_t date, int extraBytes = 0) {
        Clip clip;
        clip.text = text;
        clip.quickPasteText = text;
        clip.date = date;
        clip.clipOrder = static_cast<double>(date);
        ClipContent content;
        content.text = text;
        if (extraBytes > 0) {
            content.customFormats["Blob"] = std::vector<uint8_t>(static_cast<size_t>(extraBytes), 7);
        }
        for (const auto& [name, data] : contentToFormatMap(content)) {
            clip.formats.push_back(ClipFormat{name, data});
        }
        return clip;
    };

    int64_t oldPinned = repo.addClip(makeClip("old", 1000), false);
    int64_t middle = repo.addClip(makeClip("middle", 2000), false);
    int64_t newest = repo.addClip(makeClip("newest", 3000), false);
    CHECK(repo.setPinned(oldPinned, true));

    // Count prune keeps the pinned oldest clip and the newest clip.
    CHECK_EQ(repo.prune(2, 0), 1);
    CHECK_EQ(repo.countClips(false), 2);
    CHECK(!repo.clipById(middle).has_value());
    CHECK(repo.clipById(oldPinned).has_value());
    CHECK(repo.clipById(newest).has_value());

    // Size prune deletes oldest non-pinned clips until under the byte limit.
    repo.addClip(makeClip("big", 4000, 5000), false);
    CHECK(repo.totalDataBytes() > 4000);
    repo.prune(0, 1000);
    CHECK(repo.totalDataBytes() <= 1000);
    CHECK(repo.clipById(oldPinned).has_value());

    // No limits means nothing is deleted.
    CHECK_EQ(repo.prune(0, 0), 0);
}

TEST_CASE(repository_export_import_xml) {
    auto dir = ditto::test::uniqueTempDir("ditto-repo");
    ClipRepository source((dir / "source.db").string());
    ClipContent content;
    content.text = "export me & <keep>";
    content.files = {"/tmp/file.txt"};
    int64_t id = source.addContent(contentToFormatMap(content), 0, true);
    CHECK(id > 0);
    std::string xml = source.exportXml();
    CHECK(xml.find("DittoExport") != std::string::npos);

    ClipRepository target((dir / "target.db").string());
    int imported = target.importXml(xml);
    CHECK_EQ(imported, 1);
    auto clips = target.clips();
    REQUIRE(clips.size() == 1);
    CHECK_EQ(clips[0].text, content.text);
    auto restored = formatMapToContent([&] {
        FormatMap map;
        for (const auto& f : clips[0].formats) map[f.name] = f.data;
        return map;
    }());
    CHECK(restored.files == content.files);
}
