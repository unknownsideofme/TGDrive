#include "telegram_drive/metadata/database.hpp"

#include <sqlite3.h>
#include "telegram_drive/platform.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

namespace tgdrive::metadata {

namespace {

[[noreturn]] void throwSqliteError(sqlite3* db, const char* context) {
    const char* msg = (db != nullptr) ? sqlite3_errmsg(db) : "null sqlite3 handle";
    throw std::runtime_error(std::string(context) + ": " + msg);
}

}  // namespace

Statement::Statement(sqlite3* db, std::string_view sql) : db_(db) {
    const int rc = sqlite3_prepare_v2(db_, sql.data(), static_cast<int>(sql.size()), &stmt_, nullptr);
    if (rc != SQLITE_OK) {
        throwSqliteError(db_, "sqlite3_prepare_v2 failed");
    }
}

Statement::~Statement() {
    if (stmt_ != nullptr) {
        sqlite3_finalize(stmt_);
    }
}

Statement::Statement(Statement&& other) noexcept
    : db_(std::exchange(other.db_, nullptr)),
      stmt_(std::exchange(other.stmt_, nullptr)) {}

Statement& Statement::operator=(Statement&& other) noexcept {
    if (this != &other) {
        if (stmt_ != nullptr) {
            sqlite3_finalize(stmt_);
        }
        db_ = std::exchange(other.db_, nullptr);
        stmt_ = std::exchange(other.stmt_, nullptr);
    }
    return *this;
}

void Statement::bindText(int index, std::string_view value) {
    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("SQLite text parameter exceeds INT_MAX");
    }
    const int rc = sqlite3_bind_text(
        stmt_,
        index,
        value.data(),
        static_cast<int>(value.size()),
        SQLITE_TRANSIENT
    );
    if (rc != SQLITE_OK) {
        throwSqliteError(db_, "sqlite3_bind_text failed");
    }
}

void Statement::bindInt64(int index, std::int64_t value) {
    if (sqlite3_bind_int64(stmt_, index, value) != SQLITE_OK) {
        throwSqliteError(db_, "sqlite3_bind_int64 failed");
    }
}

void Statement::bindNull(int index) {
    if (sqlite3_bind_null(stmt_, index) != SQLITE_OK) {
        throwSqliteError(db_, "sqlite3_bind_null failed");
    }
}

bool Statement::step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    throwSqliteError(db_, "sqlite3_step failed");
}

void Statement::execute() {
    (void)step();
}

std::string Statement::columnText(int index) const {
    const unsigned char* raw = sqlite3_column_text(stmt_, index);
    if (raw == nullptr) {
        return {};
    }
    const int len = sqlite3_column_bytes(stmt_, index);
    return std::string(reinterpret_cast<const char*>(raw), static_cast<std::size_t>(len));
}

std::int64_t Statement::columnInt64(int index) const {
    return sqlite3_column_int64(stmt_, index);
}

bool Statement::columnIsNull(int index) const {
    return sqlite3_column_type(stmt_, index) == SQLITE_NULL;
}

Database::Database(const std::string& path) {
    const int rc = sqlite3_open_v2(
        path.c_str(),
        &db_,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr
    );
    if (rc != SQLITE_OK) {
        std::string message = (db_ != nullptr) ? sqlite3_errmsg(db_) : "unknown error";
        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw std::runtime_error("sqlite3_open_v2 failed: " + message);
    }

    exec("PRAGMA foreign_keys = ON;");
    exec("PRAGMA journal_mode = WAL;");
    exec("PRAGMA busy_timeout = 5000;");

    if (path != ":memory:") {
        tgdrive::platform::restrictiveChmod(path, 0600);
        tgdrive::platform::restrictiveChmod(path + "-wal", 0600);
        tgdrive::platform::restrictiveChmod(path + "-shm", 0600);
    }
}

Database::~Database() {
    if (db_ != nullptr) {
        sqlite3_close(db_);
    }
}

void Database::exec(std::string_view sql) {
    std::string query(sql);
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db_, query.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = (errMsg != nullptr) ? errMsg : sqlite3_errmsg(db_);
        sqlite3_free(errMsg);
        throw std::runtime_error("sqlite3_exec failed: " + msg);
    }
}

Statement Database::prepare(std::string_view sql) const {
    return Statement(db_, sql);
}

void Database::inTransaction(const std::function<void()>& fn) {
    exec("BEGIN IMMEDIATE;");
    try {
        fn();
        exec("COMMIT;");
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
}

}  // namespace tgdrive::metadata
