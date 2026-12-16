#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "clip.h"
#include "database.h"
#include "search.h"

namespace ditto::core {

struct ClipFilter {
    // -1: all clips, 0: top level only, >0: children of that group.
    int64_t parentId = -1;
    bool includeGroups = false;
    int limit = 0; // 0 = no limit
};

struct CopyBufferEntry {
    int64_t clipId = 0;
    int buffer = 0;
};

struct RepositoryStats {
    int clipCount = 0;
    int groupCount = 0;
    int copyBufferEntryCount = 0;
    int64_t formatBytes = 0;
    int64_t oldestDate = 0;
    int64_t newestDate = 0;
};

// SQLite-backed clip store. The schema mirrors the legacy Windows Ditto
// database (Main / Data / Types / CopyBuffers / MainDeletes) so existing
// Ditto.db files can be opened and upgraded in place.
class ClipRepository {
public:
    ClipRepository() = default;
    explicit ClipRepository(const std::string& dbPath);
    ~ClipRepository();

    ClipRepository(const ClipRepository&) = delete;
    ClipRepository& operator=(const ClipRepository&) = delete;

    void open(const std::string& dbPath);
    void close();
    bool isOpen() const;
    const std::string& path() const;

    // Returns the new id, or the id of the existing identical clip when dedupe
    // is enabled and a matching clip is already stored.
    int64_t addClip(const Clip& clip, bool dedupe = true);
    int64_t addContent(const FormatMap& formats, int64_t parentId = 0, bool dedupe = true);

    std::optional<Clip> clipById(int64_t id);
    std::vector<Clip> clips(const ClipFilter& filter = {});
    std::vector<Clip> search(const SearchOptions& options, const ClipFilter& filter = {});

    bool updateClip(const Clip& clip);
    bool deleteClip(int64_t id);
    bool deleteClipWithData(int64_t id);
    int deleteAllClips();
    int deleteByAge(int64_t olderThanEpochMs, bool skipPinned = true);
    // Deletes oldest non-pinned clips until the clip count and total format
    // storage are within the configured limits (0 = unlimited).
    int prune(int maxClips, int64_t maxTotalBytes);

    // Groups are rows in Main with bIsGroup = 1.
    int64_t createGroup(const std::string& name, int64_t parentId = 0);
    bool renameGroup(int64_t id, const std::string& name);
    bool moveClipToGroup(int64_t clipId, int64_t groupId);
    bool setPinned(int64_t clipId, bool pinned);
    bool touchClip(int64_t clipId); // bumps date and/or clipOrder to newest
    bool markPasted(int64_t clipId);

    // Copy buffers (multiple parallel clipboards).
    bool assignCopyBuffer(int buffer, int64_t clipId);
    bool removeFromCopyBuffer(int buffer, int64_t clipId);
    std::vector<Clip> clipsInCopyBuffer(int buffer);
    std::vector<int> copyBufferOf(int64_t clipId);

    int countClips(bool includeGroups = false);
    int countAllRows();
    int64_t totalDataBytes();
    RepositoryStats stats();

    // XML import / export (portable across platforms).
    std::string exportXml() const;
    int importXml(const std::string& xml);

    Database& database() { return db_; }

private:
    void ensureSchema();
    static std::string normalizeText(const std::string& text);
    Clip readClipRow(Statement& stmt);
    void loadFormats(Clip& clip);
    void insertFormats(int64_t clipId, const std::vector<ClipFormat>& formats);
    std::vector<Clip> queryClips(const std::string& whereClause);
    int64_t insertClipRow(const Clip& clip);

    Database db_;
};

} // namespace ditto::core
