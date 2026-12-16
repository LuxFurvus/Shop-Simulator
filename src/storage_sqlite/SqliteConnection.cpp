#include "SqliteConnection.h"
#include <stdexcept>

namespace shop {
SqliteConnection::SqliteConnection(const std::filesystem::path& path)
{
    const auto utf8 = path.u8string();
    const auto* name = reinterpret_cast<const char*>(utf8.c_str());
    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    const auto result = sqlite3_open_v2(name, &handle_, flags, nullptr);
    if (result != SQLITE_OK) {
        sqlite3_close(handle_);
        handle_ = nullptr;
        throw std::runtime_error("Не удалось открыть сохранение для записи. Проверьте права папки и файла ShopSimulator.db.");
    }
    const auto readOnly = sqlite3_db_readonly(handle_, "main");
    if (readOnly != 0) {
        sqlite3_close(handle_);
        handle_ = nullptr;
        throw std::runtime_error("Сохранение доступно только для чтения. Разрешите запись в файл и папку приложения.");
    }
    sqlite3_busy_timeout(handle_, 2000);
}

SqliteConnection::~SqliteConnection()
{
    sqlite3_close(handle_);
}

sqlite3* SqliteConnection::Handle() const
{
    return handle_;
}

void SqliteConnection::Execute(const char* sql)
{
    const auto result = sqlite3_exec(handle_, sql, nullptr, nullptr, nullptr);
    if (result != SQLITE_OK) {
        throw std::runtime_error("Не удалось записать или прочитать сохранение. Проверьте права записи, свободное место и блокировку базы другой программой.");
    }
}

void SqliteConnection::Rollback() noexcept
{
    sqlite3_exec(handle_, "ROLLBACK", nullptr, nullptr, nullptr);
}

SqliteStatement::SqliteStatement(SqliteConnection& connection, const char* sql)
{
    auto* database = connection.Handle();
    const auto result = sqlite3_prepare_v2(database, sql, -1, &handle_, nullptr);
    if (result != SQLITE_OK) {
        sqlite3_finalize(handle_);
        handle_ = nullptr;
        throw std::runtime_error("Не удалось прочитать структуру сохранения. База повреждена, несовместима или занята другой программой.");
    }
}

SqliteStatement::~SqliteStatement()
{
    sqlite3_finalize(handle_);
}

void SqliteStatement::Bind(int index, std::int64_t value)
{
    const auto result = sqlite3_bind_int64(handle_, index, value);
    if (result != SQLITE_OK) {
        throw std::runtime_error("Не удалось подготовить запись сохранения.");
    }
}

void SqliteStatement::Bind(int index, const std::string& value)
{
    const auto* data = value.c_str();
    const auto result = sqlite3_bind_text(handle_, index, data, -1, SQLITE_TRANSIENT);
    if (result != SQLITE_OK) {
        throw std::runtime_error("Не удалось подготовить запись сохранения.");
    }
}

bool SqliteStatement::Row()
{
    const auto result = sqlite3_step(handle_);
    if (result == SQLITE_ROW) {
        return true;
    }
    if (result == SQLITE_DONE) {
        return false;
    }
    throw std::runtime_error("Ошибка сохранения: база занята, недоступна для записи или повреждена. Действие не подтверждено.");
}

void SqliteStatement::Done()
{
    const bool unexpectedRow = Row();
    if (unexpectedRow) {
        throw std::runtime_error("Неожиданный результат записи сохранения.");
    }
}

std::int64_t SqliteStatement::Integer(int column) const
{
    const auto type = sqlite3_column_type(handle_, column);
    if (type != SQLITE_INTEGER) {
        throw std::runtime_error("В сохранении обнаружено некорректное числовое значение.");
    }
    return sqlite3_column_int64(handle_, column);
}

std::string SqliteStatement::Text(int column) const
{
    const auto* text = sqlite3_column_text(handle_, column);
    if (text == nullptr) {
        return {};
    }
    const auto* characters = reinterpret_cast<const char*>(text);
    std::string value(characters);
    return value;
}
}
