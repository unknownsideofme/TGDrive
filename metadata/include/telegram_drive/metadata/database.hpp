#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

struct sqlite3;
struct sqlite3_stmt;

namespace tgdrive::metadata {

class Statement {
public:
    Statement(sqlite3* db, std::string_view sql);
    ~Statement();

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&& other) noexcept;
    Statement& operator=(Statement&& other) noexcept;

    void bindText(int index, std::string_view value);
    void bindInt64(int index, std::int64_t value);
    void bindNull(int index);

    [[nodiscard]] bool step();
    void execute();

    [[nodiscard]] std::string columnText(int index) const;
    [[nodiscard]] std::int64_t columnInt64(int index) const;
    [[nodiscard]] bool columnIsNull(int index) const;

private:
    sqlite3* db_ = nullptr;
    sqlite3_stmt* stmt_ = nullptr;
};

class Database {
public:
    explicit Database(const std::string& path);
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    void exec(std::string_view sql);
    [[nodiscard]] Statement prepare(std::string_view sql) const;

    void inTransaction(const std::function<void()>& fn);
    [[nodiscard]] sqlite3* handle() const noexcept { return db_; }

private:
    sqlite3* db_ = nullptr;
};

}  // namespace tgdrive::metadata
