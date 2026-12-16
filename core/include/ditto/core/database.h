#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace ditto::core {

// Minimal RAII wrapper around the bundled SQLite3MC amalgamation.
class Database {
public:
    Database();
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void open(const std::string& path);
    void close();
    bool isOpen() const;
    const std::string& path() const { return path_; }

    void exec(const std::string& sql);
    int64_t lastInsertRowId() const;
    int changes() const;

    sqlite3* raw() { return db_; }

private:
    sqlite3* db_ = nullptr;
    std::string path_;
};

class Statement {
public:
    Statement(Database& db, const std::string& sql);
    ~Statement();

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    Statement& bind(int index, int64_t value);
    Statement& bind(int index, int value) { return bind(index, static_cast<int64_t>(value)); }
    Statement& bind(int index, double value);
    Statement& bind(int index, const std::string& value);
    Statement& bind(int index, const std::vector<uint8_t>& value);
    Statement& bindNull(int index);

    bool step();
    void reset();

    bool columnIsNull(int index) const;
    int64_t columnInt64(int index) const;
    int columnInt(int index) const { return static_cast<int>(columnInt64(index)); }
    double columnDouble(int index) const;
    std::string columnText(int index) const;
    std::vector<uint8_t> columnBlob(int index) const;

private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};

} // namespace ditto::core
