#include "ditto/core/database.h"

#include <utility>

#include "ditto/core/error.h"
#include "sqlite3mc_amalgamation.h"

namespace ditto::core {

Database::Database() = default;

Database::~Database() {
    close();
}

void Database::open(const std::string& path) {
    close();
    sqlite3* handle = nullptr;
    int rc = sqlite3_open_v2(path.c_str(), &handle,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                             nullptr);
    if (rc != SQLITE_OK) {
        std::string message = handle ? sqlite3_errmsg(handle) : "unable to open database";
        if (handle) {
            sqlite3_close(handle);
        }
        throw DittoError("Failed to open database '" + path + "': " + message);
    }
    db_ = handle;
    path_ = path;
    sqlite3_busy_timeout(db_, 5000);
    exec("PRAGMA foreign_keys = ON");
}

void Database::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
        path_.clear();
    }
}

bool Database::isOpen() const {
    return db_ != nullptr;
}

void Database::exec(const std::string& sql) {
    if (!db_) {
        throw DittoError("Database is not open");
    }
    char* error = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        std::string message = error ? error : sqlite3_errmsg(db_);
        if (error) {
            sqlite3_free(error);
        }
        throw DittoError("SQL error: " + message + " [" + sql + "]");
    }
}

int64_t Database::lastInsertRowId() const {
    return db_ ? sqlite3_last_insert_rowid(db_) : 0;
}

int Database::changes() const {
    return db_ ? sqlite3_changes(db_) : 0;
}

Statement::Statement(Database& db, const std::string& sql) : db_(db.raw()) {
    if (!db_) {
        throw DittoError("Database is not open");
    }
    int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr);
    if (rc != SQLITE_OK) {
        throw DittoError("Failed to prepare SQL '" + sql + "': " + sqlite3_errmsg(db_));
    }
}

Statement::~Statement() {
    if (stmt_) {
        sqlite3_finalize(stmt_);
    }
}

Statement& Statement::bind(int index, int64_t value) {
    sqlite3_bind_int64(stmt_, index, value);
    return *this;
}

Statement& Statement::bind(int index, double value) {
    sqlite3_bind_double(stmt_, index, value);
    return *this;
}

Statement& Statement::bind(int index, const std::string& value) {
    sqlite3_bind_text(stmt_, index, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    return *this;
}

Statement& Statement::bind(int index, const std::vector<uint8_t>& value) {
    if (value.empty()) {
        sqlite3_bind_blob(stmt_, index, "", 0, SQLITE_TRANSIENT);
    } else {
        sqlite3_bind_blob(stmt_, index, value.data(), static_cast<int>(value.size()),
                          SQLITE_TRANSIENT);
    }
    return *this;
}

Statement& Statement::bindNull(int index) {
    sqlite3_bind_null(stmt_, index);
    return *this;
}

bool Statement::step() {
    int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    throw DittoError(std::string("SQL step failed: ") + sqlite3_errmsg(db_));
}

void Statement::reset() {
    sqlite3_reset(stmt_);
    sqlite3_clear_bindings(stmt_);
}

bool Statement::columnIsNull(int index) const {
    return sqlite3_column_type(stmt_, index) == SQLITE_NULL;
}

int64_t Statement::columnInt64(int index) const {
    return sqlite3_column_int64(stmt_, index);
}

double Statement::columnDouble(int index) const {
    return sqlite3_column_double(stmt_, index);
}

std::string Statement::columnText(int index) const {
    const unsigned char* text = sqlite3_column_text(stmt_, index);
    int bytes = sqlite3_column_bytes(stmt_, index);
    if (!text || bytes <= 0) {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(text), static_cast<size_t>(bytes));
}

std::vector<uint8_t> Statement::columnBlob(int index) const {
    const void* data = sqlite3_column_blob(stmt_, index);
    int bytes = sqlite3_column_bytes(stmt_, index);
    if (!data || bytes <= 0) {
        return {};
    }
    const uint8_t* start = static_cast<const uint8_t*>(data);
    return std::vector<uint8_t>(start, start + bytes);
}

} // namespace ditto::core
