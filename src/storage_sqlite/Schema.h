#pragma once
#include "SqliteConnection.h"

namespace shop {
class Schema {
private:
    static void Migrate(SqliteConnection& connection, const std::filesystem::path& path);
    static void CheckForeignKeys(SqliteConnection& connection);
public:
    static void Create(SqliteConnection& connection);
    static bool Prepare(SqliteConnection& connection, bool existed, const std::filesystem::path& path);
};
}
