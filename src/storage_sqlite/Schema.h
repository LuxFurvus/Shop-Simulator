#pragma once
#include "SqliteConnection.h"

namespace shop {
class Schema {
private:
    static void CreateLegacy(SqliteConnection& connection);
    static void UpgradeCash(SqliteConnection& connection);
    static void MigrateCash(SqliteConnection& connection, const std::filesystem::path& path);
    static void Migrate(SqliteConnection& connection, const std::filesystem::path& path);
    static void CheckForeignKeys(SqliteConnection& connection);
public:
    static void Create(SqliteConnection& connection);
    static bool Prepare(SqliteConnection& connection, bool existed, const std::filesystem::path& path);
};
}
