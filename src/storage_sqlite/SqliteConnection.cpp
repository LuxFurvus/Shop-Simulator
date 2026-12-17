#include "SqliteConnection.h"
#include <stdexcept>

namespace shop {
SqliteConnection::SqliteConnection(const std::filesystem::path& path)
    : SqliteConnection(path, false) {}

SqliteConnection::SqliteConnection(const std::filesystem::path& path, bool readOnly)
{
    const auto utf8 = path.u8string();
    const auto* name = reinterpret_cast<const char*>(utf8.c_str());
    const int access = readOnly ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
    const int flags = access | SQLITE_OPEN_FULLMUTEX;
    const auto result = sqlite3_open_v2(name, &handle_, flags, nullptr);
    if (result != SQLITE_OK) {
        sqlite3_close(handle_);
        handle_ = nullptr;
        throw std::runtime_error("Не удалось открыть сохранение для записи. Проверьте права папки и файла ShopSimulator.db.");
    }
    const auto readOnlyDatabase = sqlite3_db_readonly(handle_, "main");
    if (!readOnly && readOnlyDatabase != 0) {
        sqlite3_close(handle_);
        handle_ = nullptr;
        throw std::runtime_error("Сохранение доступно только для чтения. Разрешите запись в файл и папку приложения.");
    }
    sqlite3_busy_timeout(handle_, 2000);
    const auto registered = sqlite3_create_function_v2(handle_, "shop_fold", 1, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, &SqliteConnection::FoldSql, nullptr, nullptr, nullptr);
    if (registered != SQLITE_OK) {
        sqlite3_close(handle_);
        handle_ = nullptr;
        throw std::runtime_error("Не удалось подготовить поиск в сохранении.");
    }
}

SqliteConnection::~SqliteConnection()
{
    sqlite3_close(handle_);
}

void SqliteConnection::Checkpoint()
{
    const auto result = sqlite3_wal_checkpoint_v2(handle_, "main", SQLITE_CHECKPOINT_TRUNCATE, nullptr, nullptr);
    if (result != SQLITE_OK) throw std::runtime_error("Не удалось перенести WAL в основную базу. Не перемещайте сохранение без файлов ShopSimulator.db-wal и ShopSimulator.db-shm; устраните блокировку или ошибку записи и повторно закройте приложение.");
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

void SqliteStatement::BindReal(int index, double value)
{
    const int result = sqlite3_bind_double(handle_, index, value);
    if (result != SQLITE_OK) throw std::runtime_error("Не удалось записать параметр адаптации.");
}

double SqliteStatement::Real(int column) const
{
    const int type = sqlite3_column_type(handle_, column);
    if (type != SQLITE_FLOAT && type != SQLITE_INTEGER) throw std::runtime_error("Некорректное число в параметрах адаптации.");
    return sqlite3_column_double(handle_, column);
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

namespace shop {
std::string SqliteConnection::Fold(const std::string& text)
{
    std::string result;
    const auto size = text.size();
    for (std::size_t index = 0; index < size; ++index) {
        auto first = static_cast<unsigned char>(text[index]);
        if (first >= 'A' && first <= 'Z') first += 32;
        if (first == 0xD0 && index + 1 < size) {
            auto second = static_cast<unsigned char>(text[index + 1]);
            if (second >= 0x90 && second <= 0x9F) {
                result += static_cast<char>(0xD0);
                result += static_cast<char>(second + 32);
                ++index;
                continue;
            }
            if (second >= 0xA0 && second <= 0xAF) {
                result += static_cast<char>(0xD1);
                result += static_cast<char>(second - 32);
                ++index;
                continue;
            }
            if (second == 0x81) {
                result += static_cast<char>(0xD1);
                result += static_cast<char>(0x91);
                ++index;
                continue;
            }
        }
        result += static_cast<char>(first);
    }
    return result;
}

void SqliteConnection::FoldSql(sqlite3_context* context, int count, sqlite3_value** values)
{
    try {
        if (count != 1) { sqlite3_result_null(context); return; }
        const auto* bytes = sqlite3_value_text(values[0]);
        if (bytes == nullptr) { sqlite3_result_null(context); return; }
        const auto* chars = reinterpret_cast<const char*>(bytes);
        const auto length = sqlite3_value_bytes(values[0]);
        const std::string source(chars, length);
        const auto folded = Fold(source);
        const auto* data = folded.c_str();
        const auto size = folded.size();
        sqlite3_result_text64(context, data, size, SQLITE_TRANSIENT, SQLITE_UTF8);
    } catch (...) {
        sqlite3_result_error_nomem(context);
    }
}

void SqliteConnection::Backup(const std::filesystem::path& path)
{
    const auto utf8 = path.u8string();
    const auto* name = reinterpret_cast<const char*>(utf8.c_str());
    sqlite3* destination = nullptr;
    const auto opened = sqlite3_open_v2(name, &destination, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (opened != SQLITE_OK) {
        sqlite3_close(destination);
        throw std::runtime_error("Не удалось создать резервную копию перед миграцией. Исходная база не изменена.");
    }
    auto* backup = sqlite3_backup_init(destination, "main", handle_, "main");
    int step = SQLITE_ERROR;
    int finished = SQLITE_ERROR;
    if (backup != nullptr) {
        step = sqlite3_backup_step(backup, -1);
        finished = sqlite3_backup_finish(backup);
    }
    const auto closed = sqlite3_close(destination);
    if (step != SQLITE_DONE || finished != SQLITE_OK || closed != SQLITE_OK) {
        throw std::runtime_error("Резервное копирование не завершено. Миграция не начата; исходная база не изменена.");
    }
}
}
