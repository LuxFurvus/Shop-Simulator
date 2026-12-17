#pragma once
#include <sqlite3.h>
#include <cstdint>
#include <filesystem>
#include <string>

namespace shop {
class SqliteConnection {
private:
    sqlite3* handle_ = nullptr;
private:
    static std::string Fold(const std::string& text);
    static void FoldSql(sqlite3_context* context, int count, sqlite3_value** values);
public:
    explicit SqliteConnection(const std::filesystem::path& path);
    SqliteConnection(const std::filesystem::path& path, bool readOnly);
    ~SqliteConnection();
    SqliteConnection(const SqliteConnection&) = delete;
    SqliteConnection& operator=(const SqliteConnection&) = delete;
    sqlite3* Handle() const;
    void Execute(const char* sql);
    void Rollback() noexcept;
    void Backup(const std::filesystem::path& path);
    void Checkpoint();
};

class SqliteStatement {
private:
    sqlite3_stmt* handle_ = nullptr;
public:
    SqliteStatement(SqliteConnection& connection, const char* sql);
    ~SqliteStatement();
    SqliteStatement(const SqliteStatement&) = delete;
    SqliteStatement& operator=(const SqliteStatement&) = delete;
    void Bind(int index, std::int64_t value);
    void Bind(int index, const std::string& value);
    void BindReal(int index, double value);
    double Real(int column) const;
    bool Row();
    void Done();
    std::int64_t Integer(int column) const;
    std::string Text(int column) const;
};
}
