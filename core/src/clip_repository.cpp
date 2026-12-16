#include "ditto/core/clip_repository.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "ditto/core/error.h"

namespace ditto::core {
namespace {

int64_t nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

int64_t asInt64(int64_t value) {
    return value;
}

std::string xmlEscape(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string xmlUnescape(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '&') {
            size_t semi = value.find(';', i);
            if (semi != std::string::npos) {
                std::string entity = value.substr(i + 1, semi - i - 1);
                if (entity == "amp") { out.push_back('&'); i = semi; continue; }
                if (entity == "lt") { out.push_back('<'); i = semi; continue; }
                if (entity == "gt") { out.push_back('>'); i = semi; continue; }
                if (entity == "quot") { out.push_back('"'); i = semi; continue; }
                if (entity == "apos") { out.push_back('\''); i = semi; continue; }
            }
        }
        out.push_back(value[i]);
    }
    return out;
}

std::string base64Encode(const std::vector<uint8_t>& data) {
    static const char* alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < data.size()) {
        uint32_t triple = (static_cast<uint32_t>(data[i]) << 16) |
                          (static_cast<uint32_t>(data[i + 1]) << 8) |
                          static_cast<uint32_t>(data[i + 2]);
        out.push_back(alphabet[(triple >> 18) & 0x3F]);
        out.push_back(alphabet[(triple >> 12) & 0x3F]);
        out.push_back(alphabet[(triple >> 6) & 0x3F]);
        out.push_back(alphabet[triple & 0x3F]);
        i += 3;
    }
    if (i < data.size()) {
        uint32_t triple = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < data.size()) {
            triple |= static_cast<uint32_t>(data[i + 1]) << 8;
        }
        out.push_back(alphabet[(triple >> 18) & 0x3F]);
        out.push_back(alphabet[(triple >> 12) & 0x3F]);
        out.push_back(i + 1 < data.size() ? alphabet[(triple >> 6) & 0x3F] : '=');
        out.push_back('=');
    }
    return out;
}

std::vector<uint8_t> base64Decode(const std::string& input) {
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<uint8_t> out;
    uint32_t buffer = 0;
    int bits = 0;
    for (char c : input) {
        if (c == '=' || c == '\r' || c == '\n' || c == ' ' || c == '\t') {
            continue;
        }
        int v = value(c);
        if (v < 0) {
            continue;
        }
        buffer = (buffer << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

std::string attrValue(const std::string& attributes, const std::string& name) {
    std::string needle = name + "=\"";
    size_t pos = attributes.find(needle);
    if (pos == std::string::npos) {
        return {};
    }
    pos += needle.size();
    size_t end = attributes.find('"', pos);
    if (end == std::string::npos) {
        return {};
    }
    return xmlUnescape(attributes.substr(pos, end - pos));
}

std::vector<ClipFormat> sortedFormats(const std::vector<ClipFormat>& formats) {
    std::vector<ClipFormat> out = formats;
    std::sort(out.begin(), out.end(), [](const ClipFormat& a, const ClipFormat& b) {
        return a.name < b.name;
    });
    return out;
}

bool sameFormats(const std::vector<ClipFormat>& a, const std::vector<ClipFormat>& b) {
    return sortedFormats(a) == sortedFormats(b);
}

uint32_t computeCrc(const Clip& clip) {
    FormatMap map;
    for (const auto& f : clip.formats) {
        map[f.name] = f.data;
    }
    ClipContent content = formatMapToContent(map);
    std::string seed = clip.text;
    if (seed.empty()) {
        seed = contentPreview(content);
    }
    std::string payload = seed;
    for (const auto& f : sortedFormats(clip.formats)) {
        payload += '\x1f';
        payload += f.name;
        payload += '\x1f';
        payload.append(reinterpret_cast<const char*>(f.data.data()), f.data.size());
    }
    return crc32Of(payload);
}

} // namespace

ClipRepository::ClipRepository(const std::string& dbPath) {
    open(dbPath);
}

ClipRepository::~ClipRepository() {
    close();
}

void ClipRepository::open(const std::string& dbPath) {
    db_.open(dbPath);
    ensureSchema();
}

void ClipRepository::close() {
    db_.close();
}

bool ClipRepository::isOpen() const {
    return db_.isOpen();
}

const std::string& ClipRepository::path() const {
    return db_.path();
}

void ClipRepository::ensureSchema() {
    db_.exec("PRAGMA auto_vacuum = 1");
    db_.exec("PRAGMA journal_mode = WAL");
    db_.exec("PRAGMA synchronous = NORMAL");

    db_.exec(
        "CREATE TABLE IF NOT EXISTS Main("
        "lID INTEGER PRIMARY KEY AUTOINCREMENT, "
        "lDate INTEGER, "
        "mText TEXT, "
        "lShortCut INTEGER, "
        "lDontAutoDelete INTEGER, "
        "CRC INTEGER, "
        "bIsGroup INTEGER, "
        "lParentID INTEGER, "
        "QuickPasteText TEXT, "
        "clipOrder REAL, "
        "clipGroupOrder REAL, "
        "globalShortCut INTEGER, "
        "lastPasteDate INTEGER, "
        "stickyClipOrder REAL, "
        "stickyClipGroupOrder REAL, "
        "MoveToGroupShortCut INTEGER, "
        "GlobalMoveToGroupShortCut INTEGER)");

    db_.exec(
        "CREATE TABLE IF NOT EXISTS Data("
        "lID INTEGER PRIMARY KEY AUTOINCREMENT, "
        "lParentID INTEGER, "
        "strClipBoardFormat TEXT, "
        "ooData BLOB)");

    db_.exec(
        "CREATE TABLE IF NOT EXISTS Types("
        "lID INTEGER PRIMARY KEY AUTOINCREMENT, "
        "TypeText TEXT)");

    db_.exec(
        "CREATE TABLE IF NOT EXISTS CopyBuffers("
        "lID INTEGER PRIMARY KEY AUTOINCREMENT, "
        "lClipID INTEGER, "
        "lCopyBuffer INTEGER)");

    db_.exec(
        "CREATE TABLE IF NOT EXISTS MainDeletes("
        "clipID INTEGER, "
        "modifiedDate)");

    db_.exec("CREATE UNIQUE INDEX IF NOT EXISTS Main_ID on Main(lID ASC)");
    db_.exec("CREATE UNIQUE INDEX IF NOT EXISTS Data_ID on Data(lID ASC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_ClipOrder on Main(clipOrder DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_ClipGroupOrder on Main(clipGroupOrder DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_ParentId on Main(lParentID DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_IsGroup on Main(bIsGroup DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_ShortCut on Main(lShortCut DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Data_ParentId_Format ON Data(lParentID COLLATE BINARY ASC, strClipBoardFormat COLLATE NOCASE ASC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_TopLevelParentID ON Main(lParentId ASC, stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_TopLevel ON Main(stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_InGroup2 ON Main(lParentId ASC, stickyClipGroupOrder DESC, bIsGroup ASC, clipGroupOrder DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_ShortCut2 on Main(lShortCut DESC, globalShortCut DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_MoveToGroup on Main(MoveToGroupShortCut DESC, GlobalMoveToGroupShortCut DESC)");
    db_.exec("CREATE INDEX IF NOT EXISTS Main_CRC on Main(CRC ASC)");

    db_.exec(
        "CREATE TRIGGER IF NOT EXISTS delete_data_trigger BEFORE DELETE ON Main FOR EACH ROW "
        "BEGIN INSERT INTO MainDeletes VALUES(old.lID, datetime('now')); END");

    db_.exec(
        "CREATE TRIGGER IF NOT EXISTS MainDeletes_delete_data_trigger BEFORE DELETE ON MainDeletes "
        "FOR EACH ROW BEGIN "
        "DELETE FROM CopyBuffers WHERE lClipID = old.clipID; "
        "DELETE FROM Data WHERE lParentID = old.clipID; "
        "END");
}

std::string ClipRepository::normalizeText(const std::string& text) {
    return text;
}

Clip ClipRepository::readClipRow(Statement& stmt) {
    Clip clip;
    clip.id = stmt.columnInt64(0);
    clip.date = stmt.columnInt64(1);
    clip.text = stmt.columnText(2);
    clip.shortcut = stmt.columnInt64(3);
    clip.dontAutoDelete = stmt.columnInt64(4) != 0;
    clip.crc = static_cast<uint32_t>(stmt.columnInt64(5));
    clip.isGroup = stmt.columnInt64(6) != 0;
    clip.parentId = stmt.columnInt64(7);
    clip.quickPasteText = stmt.columnText(8);
    clip.clipOrder = stmt.columnDouble(9);
    clip.clipGroupOrder = stmt.columnDouble(10);
    clip.globalShortcut = stmt.columnInt64(11);
    clip.lastPasteDate = stmt.columnInt64(12);
    clip.stickyClipOrder = stmt.columnDouble(13);
    clip.stickyClipGroupOrder = stmt.columnDouble(14);
    clip.moveToGroupShortcut = stmt.columnInt64(15);
    clip.globalMoveToGroupShortcut = stmt.columnInt64(16);
    loadFormats(clip);
    if (clip.text.empty() && !clip.isGroup) {
        FormatMap map;
        for (const auto& f : clip.formats) {
            map[f.name] = f.data;
        }
        clip.text = contentPreview(formatMapToContent(map));
    }
    if (clip.quickPasteText.empty()) {
        clip.quickPasteText = clip.text;
    }
    return clip;
}

void ClipRepository::loadFormats(Clip& clip) {
    Statement stmt(db_, "SELECT strClipBoardFormat, ooData FROM Data WHERE lParentID = ? ORDER BY lID ASC");
    stmt.bind(1, clip.id);
    while (stmt.step()) {
        ClipFormat format;
        format.name = stmt.columnText(0);
        format.data = stmt.columnBlob(1);
        clip.formats.push_back(std::move(format));
    }
}

void ClipRepository::insertFormats(int64_t clipId, const std::vector<ClipFormat>& formats) {
    Statement stmt(db_, "INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)");
    for (const auto& format : formats) {
        stmt.bind(1, clipId);
        stmt.bind(2, format.name);
        stmt.bind(3, format.data);
        stmt.step();
        stmt.reset();
    }
}

std::vector<Clip> ClipRepository::queryClips(const std::string& whereClause) {
    std::string sql =
        "SELECT lID, lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, "
        "QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, "
        "stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut "
        "FROM Main ";
    if (!whereClause.empty()) {
        sql += "WHERE " + whereClause + " ";
    }
    sql += "ORDER BY "
           "(CASE WHEN lParentID = 0 OR lParentID IS NULL THEN stickyClipOrder ELSE stickyClipGroupOrder END) DESC, "
           "(CASE WHEN lParentID = 0 OR lParentID IS NULL THEN clipOrder ELSE clipGroupOrder END) DESC, "
           "lID DESC";

    Statement stmt(db_, sql);
    std::vector<Clip> result;
    while (stmt.step()) {
        result.push_back(readClipRow(stmt));
    }
    return result;
}

std::vector<Clip> ClipRepository::clips(const ClipFilter& filter) {
    std::ostringstream where;
    bool needAnd = false;
    if (filter.parentId >= 0) {
        where << "lParentID = " << asInt64(filter.parentId);
        needAnd = true;
    }
    if (!filter.includeGroups) {
        if (needAnd) where << " AND ";
        where << "bIsGroup = 0";
    }
    std::string clause = where.str();
    if (filter.limit > 0) {
        clause += " LIMIT " + std::to_string(filter.limit);
    }
    return queryClips(clause);
}

std::vector<Clip> ClipRepository::search(const SearchOptions& options, const ClipFilter& filter) {
    auto all = clips(filter);
    return filterClips(all, options);
}

std::optional<Clip> ClipRepository::clipById(int64_t id) {
    Statement stmt(db_,
        "SELECT lID, lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, "
        "QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, "
        "stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut "
        "FROM Main WHERE lID = ?");
    stmt.bind(1, id);
    if (!stmt.step()) {
        return std::nullopt;
    }
    return readClipRow(stmt);
}

int64_t ClipRepository::insertClipRow(const Clip& clip) {
    Statement stmt(db_,
        "INSERT INTO Main(lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, "
        "QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, "
        "stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut) "
        "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    stmt.bind(1, clip.date);
    stmt.bind(2, clip.text);
    stmt.bind(3, clip.shortcut);
    stmt.bind(4, clip.dontAutoDelete ? 1 : 0);
    stmt.bind(5, static_cast<int64_t>(clip.crc));
    stmt.bind(6, clip.isGroup ? 1 : 0);
    stmt.bind(7, clip.parentId);
    stmt.bind(8, clip.quickPasteText);
    stmt.bind(9, clip.clipOrder);
    stmt.bind(10, clip.clipGroupOrder);
    stmt.bind(11, clip.globalShortcut);
    stmt.bind(12, clip.lastPasteDate);
    stmt.bind(13, clip.stickyClipOrder);
    stmt.bind(14, clip.stickyClipGroupOrder);
    stmt.bind(15, clip.moveToGroupShortcut);
    stmt.bind(16, clip.globalMoveToGroupShortcut);
    stmt.step();
    return db_.lastInsertRowId();
}

int64_t ClipRepository::addClip(const Clip& input, bool dedupe) {
    Clip clip = input;
    if (clip.date == 0) {
        clip.date = nowMs();
    }
    if (clip.clipOrder == 0) {
        clip.clipOrder = static_cast<double>(clip.date);
    }
    if (clip.parentId != 0 && clip.clipGroupOrder == 0) {
        clip.clipGroupOrder = static_cast<double>(clip.date);
    }
    if (clip.crc == 0) {
        clip.crc = computeCrc(clip);
    }
    if (clip.quickPasteText.empty()) {
        clip.quickPasteText = clip.text;
    }

    if (dedupe && !clip.isGroup) {
        Statement stmt(db_,
            "SELECT lID, lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, "
            "QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, "
            "stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, GlobalMoveToGroupShortCut "
            "FROM Main WHERE bIsGroup = 0 AND CRC = ? ORDER BY lID DESC");
        stmt.bind(1, static_cast<int64_t>(clip.crc));
        while (stmt.step()) {
            Clip existing = readClipRow(stmt);
            if (existing.parentId == clip.parentId && sameFormats(existing.formats, clip.formats)) {
                Statement update(db_, "UPDATE Main SET lDate = ?, clipOrder = ?, clipGroupOrder = ? WHERE lID = ?");
                update.bind(1, clip.date);
                update.bind(2, static_cast<double>(clip.date));
                update.bind(3, static_cast<double>(clip.date));
                update.bind(4, existing.id);
                update.step();
                return existing.id;
            }
        }
    }

    db_.exec("BEGIN");
    try {
        int64_t id = insertClipRow(clip);
        insertFormats(id, clip.formats);
        db_.exec("COMMIT");
        return id;
    } catch (...) {
        db_.exec("ROLLBACK");
        throw;
    }
}

int64_t ClipRepository::addContent(const FormatMap& formats, int64_t parentId, bool dedupe) {
    ClipContent content = formatMapToContent(formats);
    Clip clip;
    clip.text = contentPreview(content);
    clip.quickPasteText = clip.text;
    clip.parentId = parentId;
    clip.date = nowMs();
    clip.clipOrder = static_cast<double>(clip.date);
    clip.clipGroupOrder = static_cast<double>(clip.date);
    for (const auto& [name, data] : formats) {
        clip.formats.push_back(ClipFormat{name, data});
    }
    clip.crc = computeCrc(clip);
    return addClip(clip, dedupe);
}

bool ClipRepository::updateClip(const Clip& clip) {
    if (clip.id <= 0) {
        return false;
    }
    db_.exec("BEGIN");
    try {
        Statement stmt(db_,
            "UPDATE Main SET lDate = ?, mText = ?, lShortCut = ?, lDontAutoDelete = ?, CRC = ?, "
            "bIsGroup = ?, lParentID = ?, QuickPasteText = ?, clipOrder = ?, clipGroupOrder = ?, "
            "globalShortCut = ?, lastPasteDate = ?, stickyClipOrder = ?, stickyClipGroupOrder = ?, "
            "MoveToGroupShortCut = ?, GlobalMoveToGroupShortCut = ? WHERE lID = ?");
        stmt.bind(1, clip.date);
        stmt.bind(2, clip.text);
        stmt.bind(3, clip.shortcut);
        stmt.bind(4, clip.dontAutoDelete ? 1 : 0);
        stmt.bind(5, static_cast<int64_t>(clip.crc));
        stmt.bind(6, clip.isGroup ? 1 : 0);
        stmt.bind(7, clip.parentId);
        stmt.bind(8, clip.quickPasteText);
        stmt.bind(9, clip.clipOrder);
        stmt.bind(10, clip.clipGroupOrder);
        stmt.bind(11, clip.globalShortcut);
        stmt.bind(12, clip.lastPasteDate);
        stmt.bind(13, clip.stickyClipOrder);
        stmt.bind(14, clip.stickyClipGroupOrder);
        stmt.bind(15, clip.moveToGroupShortcut);
        stmt.bind(16, clip.globalMoveToGroupShortcut);
        stmt.bind(17, clip.id);
        stmt.step();
        bool changed = db_.changes() > 0;
        if (!clip.formats.empty()) {
            Statement del(db_, "DELETE FROM Data WHERE lParentID = ?");
            del.bind(1, clip.id);
            del.step();
            insertFormats(clip.id, clip.formats);
        }
        db_.exec("COMMIT");
        return changed;
    } catch (...) {
        db_.exec("ROLLBACK");
        throw;
    }
}

bool ClipRepository::deleteClip(int64_t id) {
    return deleteClipWithData(id);
}

bool ClipRepository::deleteClipWithData(int64_t id) {
    db_.exec("BEGIN");
    try {
        Statement delMain(db_, "DELETE FROM Main WHERE lID = ?");
        delMain.bind(1, id);
        delMain.step();
        bool removed = db_.changes() > 0;
        // Fire the legacy MainDeletes cleanup trigger, then make sure the
        // dependent rows are gone even on databases created without triggers.
        Statement delDeletes(db_, "DELETE FROM MainDeletes WHERE clipID = ?");
        delDeletes.bind(1, id);
        delDeletes.step();
        Statement delData(db_, "DELETE FROM Data WHERE lParentID = ?");
        delData.bind(1, id);
        delData.step();
        Statement delBuffers(db_, "DELETE FROM CopyBuffers WHERE lClipID = ?");
        delBuffers.bind(1, id);
        delBuffers.step();
        db_.exec("COMMIT");
        return removed;
    } catch (...) {
        db_.exec("ROLLBACK");
        throw;
    }
}

int ClipRepository::deleteAllClips() {
    auto all = clips(ClipFilter{-1, true, 0});
    int removed = 0;
    for (const auto& clip : all) {
        if (deleteClipWithData(clip.id)) {
            ++removed;
        }
    }
    return removed;
}

int ClipRepository::deleteByAge(int64_t olderThanEpochMs, bool skipPinned) {
    auto all = clips(ClipFilter{-1, false, 0});
    int removed = 0;
    for (const auto& clip : all) {
        if (clip.date >= olderThanEpochMs) continue;
        if (skipPinned && (clip.pinned() || clip.dontAutoDelete)) continue;
        if (deleteClipWithData(clip.id)) {
            ++removed;
        }
    }
    return removed;
}

int ClipRepository::prune(int maxClips, int64_t maxTotalBytes) {
    if (maxClips <= 0 && maxTotalBytes <= 0) {
        return 0;
    }
    int removed = 0;
    while (true) {
        bool needPrune = false;
        if (maxClips > 0 && countClips(false) > maxClips) {
            needPrune = true;
        }
        if (maxTotalBytes > 0 && totalDataBytes() > maxTotalBytes) {
            needPrune = true;
        }
        if (!needPrune) {
            break;
        }
        auto all = clips(ClipFilter{-1, false, 0});
        bool deleted = false;
        for (auto it = all.rbegin(); it != all.rend(); ++it) {
            if (it->pinned() || it->dontAutoDelete) {
                continue;
            }
            if (deleteClipWithData(it->id)) {
                ++removed;
                deleted = true;
                break;
            }
        }
        if (!deleted) {
            break;
        }
    }
    return removed;
}

int64_t ClipRepository::createGroup(const std::string& name, int64_t parentId) {
    Clip group;
    group.isGroup = true;
    group.text = name;
    group.quickPasteText = name;
    group.parentId = parentId;
    group.date = nowMs();
    group.clipOrder = static_cast<double>(group.date);
    group.clipGroupOrder = static_cast<double>(group.date);
    db_.exec("BEGIN");
    try {
        int64_t id = insertClipRow(group);
        db_.exec("COMMIT");
        return id;
    } catch (...) {
        db_.exec("ROLLBACK");
        throw;
    }
}

bool ClipRepository::renameGroup(int64_t id, const std::string& name) {
    Statement stmt(db_, "UPDATE Main SET mText = ?, QuickPasteText = ? WHERE lID = ? AND bIsGroup = 1");
    stmt.bind(1, name);
    stmt.bind(2, name);
    stmt.bind(3, id);
    stmt.step();
    return db_.changes() > 0;
}

bool ClipRepository::moveClipToGroup(int64_t clipId, int64_t groupId) {
    double order = static_cast<double>(nowMs());
    Statement stmt(db_,
        "UPDATE Main SET lParentID = ?, clipGroupOrder = CASE WHEN ? = 0 THEN clipOrder ELSE ? END WHERE lID = ?");
    stmt.bind(1, groupId);
    stmt.bind(2, groupId);
    stmt.bind(3, order);
    stmt.bind(4, clipId);
    stmt.step();
    return db_.changes() > 0;
}

bool ClipRepository::setPinned(int64_t clipId, bool pinned) {
    auto clip = clipById(clipId);
    if (!clip) {
        return false;
    }
    double value = pinned ? 1.0 : 0.0;
    Statement stmt(db_, "UPDATE Main SET stickyClipOrder = ?, stickyClipGroupOrder = ? WHERE lID = ?");
    stmt.bind(1, clip->parentId == 0 ? value : 0.0);
    stmt.bind(2, clip->parentId == 0 ? 0.0 : value);
    stmt.bind(3, clipId);
    stmt.step();
    return db_.changes() > 0;
}

bool ClipRepository::touchClip(int64_t clipId) {
    int64_t now = nowMs();
    Statement stmt(db_,
        "UPDATE Main SET lDate = ?, "
        "clipOrder = CASE WHEN lParentID = 0 OR lParentID IS NULL THEN ? ELSE clipOrder END, "
        "clipGroupOrder = CASE WHEN lParentID = 0 OR lParentID IS NULL THEN clipGroupOrder ELSE ? END "
        "WHERE lID = ?");
    stmt.bind(1, now);
    stmt.bind(2, static_cast<double>(now));
    stmt.bind(3, static_cast<double>(now));
    stmt.bind(4, clipId);
    stmt.step();
    return db_.changes() > 0;
}

bool ClipRepository::markPasted(int64_t clipId) {
    Statement stmt(db_, "UPDATE Main SET lastPasteDate = ? WHERE lID = ?");
    stmt.bind(1, nowMs());
    stmt.bind(2, clipId);
    stmt.step();
    return db_.changes() > 0;
}

bool ClipRepository::assignCopyBuffer(int buffer, int64_t clipId) {
    Statement exists(db_, "SELECT 1 FROM CopyBuffers WHERE lCopyBuffer = ? AND lClipID = ?");
    exists.bind(1, buffer);
    exists.bind(2, clipId);
    if (exists.step()) {
        return true;
    }
    Statement stmt(db_, "INSERT INTO CopyBuffers(lClipID, lCopyBuffer) VALUES(?, ?)");
    stmt.bind(1, clipId);
    stmt.bind(2, buffer);
    stmt.step();
    return true;
}

bool ClipRepository::removeFromCopyBuffer(int buffer, int64_t clipId) {
    Statement stmt(db_, "DELETE FROM CopyBuffers WHERE lCopyBuffer = ? AND lClipID = ?");
    stmt.bind(1, buffer);
    stmt.bind(2, clipId);
    stmt.step();
    return db_.changes() > 0;
}

std::vector<Clip> ClipRepository::clipsInCopyBuffer(int buffer) {
    Statement ids(db_, "SELECT lClipID FROM CopyBuffers WHERE lCopyBuffer = ? ORDER BY lID ASC");
    ids.bind(1, buffer);
    std::vector<int64_t> clipIds;
    while (ids.step()) {
        clipIds.push_back(ids.columnInt64(0));
    }
    std::vector<Clip> result;
    for (int64_t id : clipIds) {
        auto clip = clipById(id);
        if (clip) {
            result.push_back(std::move(*clip));
        }
    }
    return result;
}

std::vector<int> ClipRepository::copyBufferOf(int64_t clipId) {
    Statement stmt(db_, "SELECT lCopyBuffer FROM CopyBuffers WHERE lClipID = ? ORDER BY lCopyBuffer ASC");
    stmt.bind(1, clipId);
    std::vector<int> result;
    while (stmt.step()) {
        result.push_back(stmt.columnInt(0));
    }
    return result;
}

int ClipRepository::countClips(bool includeGroups) {
    Statement stmt(db_, includeGroups
        ? "SELECT COUNT(*) FROM Main"
        : "SELECT COUNT(*) FROM Main WHERE bIsGroup = 0");
    if (stmt.step()) {
        return stmt.columnInt(0);
    }
    return 0;
}

int ClipRepository::countAllRows() {
    Statement stmt(db_, "SELECT COUNT(*) FROM Main");
    if (stmt.step()) {
        return stmt.columnInt(0);
    }
    return 0;
}

int64_t ClipRepository::totalDataBytes() {
    Statement stmt(db_, "SELECT COALESCE(SUM(length(ooData)), 0) FROM Data");
    if (stmt.step()) {
        return stmt.columnInt64(0);
    }
    return 0;
}

RepositoryStats ClipRepository::stats() {
    RepositoryStats result;
    {
        Statement stmt(db_, "SELECT "
            "SUM(CASE WHEN bIsGroup = 0 THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN bIsGroup = 1 THEN 1 ELSE 0 END), "
            "MIN(CASE WHEN bIsGroup = 0 THEN lDate ELSE NULL END), "
            "MAX(CASE WHEN bIsGroup = 0 THEN lDate ELSE NULL END) "
            "FROM Main");
        if (stmt.step()) {
            result.clipCount = stmt.columnIsNull(0) ? 0 : stmt.columnInt(0);
            result.groupCount = stmt.columnIsNull(1) ? 0 : stmt.columnInt(1);
            result.oldestDate = stmt.columnIsNull(2) ? 0 : stmt.columnInt64(2);
            result.newestDate = stmt.columnIsNull(3) ? 0 : stmt.columnInt64(3);
        }
    }
    {
        Statement stmt(db_, "SELECT COUNT(*) FROM CopyBuffers");
        if (stmt.step()) {
            result.copyBufferEntryCount = stmt.columnInt(0);
        }
    }
    result.formatBytes = totalDataBytes();
    return result;
}

std::string ClipRepository::exportXml() const {
    auto all = const_cast<ClipRepository*>(this)->clips(ClipFilter{-1, true, 0});
    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<DittoExport version=\"1\">\n";
    for (const auto& clip : all) {
        xml << "  <Clip id=\"" << clip.id << "\" date=\"" << clip.date
            << "\" parentId=\"" << clip.parentId << "\" isGroup=\"" << (clip.isGroup ? 1 : 0)
            << "\" pinned=\"" << (clip.pinned() ? 1 : 0)
            << "\" dontAutoDelete=\"" << (clip.dontAutoDelete ? 1 : 0)
            << "\" shortcut=\"" << clip.shortcut << "\" globalShortcut=\"" << clip.globalShortcut
            << "\" crc=\"" << clip.crc << "\" text=\"" << xmlEscape(clip.text)
            << "\" quickPasteText=\"" << xmlEscape(clip.quickPasteText) << "\">\n";
        for (const auto& format : clip.formats) {
            xml << "    <Format name=\"" << xmlEscape(format.name) << "\">"
                << base64Encode(format.data) << "</Format>\n";
        }
        xml << "  </Clip>\n";
    }
    xml << "</DittoExport>\n";
    return xml.str();
}

int ClipRepository::importXml(const std::string& xml) {
    int imported = 0;
    size_t pos = 0;
    while (true) {
        size_t start = xml.find("<Clip ", pos);
        if (start == std::string::npos) {
            break;
        }
        size_t openEnd = xml.find('>', start);
        if (openEnd == std::string::npos) {
            break;
        }
        size_t close = xml.find("</Clip>", openEnd);
        if (close == std::string::npos) {
            break;
        }
        std::string attrs = xml.substr(start + 6, openEnd - start - 6);
        std::string body = xml.substr(openEnd + 1, close - openEnd - 1);

        Clip clip;
        clip.date = std::strtoll(attrValue(attrs, "date").c_str(), nullptr, 10);
        clip.parentId = std::strtoll(attrValue(attrs, "parentId").c_str(), nullptr, 10);
        clip.isGroup = attrValue(attrs, "isGroup") == "1";
        bool pinned = attrValue(attrs, "pinned") == "1";
        clip.dontAutoDelete = attrValue(attrs, "dontAutoDelete") == "1";
        clip.shortcut = std::strtoll(attrValue(attrs, "shortcut").c_str(), nullptr, 10);
        clip.globalShortcut = std::strtoll(attrValue(attrs, "globalShortcut").c_str(), nullptr, 10);
        clip.text = attrValue(attrs, "text");
        clip.quickPasteText = attrValue(attrs, "quickPasteText");
        clip.clipOrder = static_cast<double>(clip.date);
        clip.clipGroupOrder = static_cast<double>(clip.date);
        if (pinned) {
            if (clip.parentId == 0) clip.stickyClipOrder = 1.0;
            else clip.stickyClipGroupOrder = 1.0;
        }

        size_t fmtPos = 0;
        while (true) {
            size_t fs = body.find("<Format name=\"", fmtPos);
            if (fs == std::string::npos) break;
            size_t nameStart = fs + 14;
            size_t nameEnd = body.find('"', nameStart);
            if (nameEnd == std::string::npos) break;
            size_t tagEnd = body.find('>', nameEnd);
            if (tagEnd == std::string::npos) break;
            size_t fmtClose = body.find("</Format>", tagEnd);
            if (fmtClose == std::string::npos) break;
            ClipFormat format;
            format.name = xmlUnescape(body.substr(nameStart, nameEnd - nameStart));
            format.data = base64Decode(body.substr(tagEnd + 1, fmtClose - tagEnd - 1));
            clip.formats.push_back(std::move(format));
            fmtPos = fmtClose + 9;
        }

        if (clip.isGroup) {
            createGroup(clip.text, clip.parentId);
        } else {
            if (clip.text.empty() && !clip.formats.empty()) {
                FormatMap map;
                for (const auto& f : clip.formats) map[f.name] = f.data;
                clip.text = contentPreview(formatMapToContent(map));
            }
            addClip(clip, false);
        }
        ++imported;
        pos = close + 7;
    }
    return imported;
}

} // namespace ditto::core
