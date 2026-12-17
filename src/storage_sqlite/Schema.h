#pragma once
#include "SqliteConnection.h"
#include <shop/Contracts.h>

namespace shop {
class Schema {
private:
    static void MigrateAdaptation(SqliteConnection& connection, const std::filesystem::path& path);
    static void UpgradeNetwork(SqliteConnection& connection);
    static void MigrateNetwork(SqliteConnection& connection, const std::filesystem::path& path);
    static void CreateLegacy(SqliteConnection& connection);
    static void UpgradeCash(SqliteConnection& connection);
    static void MigrateCash(SqliteConnection& connection, const std::filesystem::path& path);
    static void Migrate(SqliteConnection& connection, const std::filesystem::path& path);
    static void CheckForeignKeys(SqliteConnection& connection);
    static void UpgradeSimulation(SqliteConnection& connection, const RandomState& random);
    static void MigrateSimulation(SqliteConnection& connection, const std::filesystem::path& path, const RandomState& random);
public:
    static void CreateAdaptation(SqliteConnection& connection);
    static void CreateNetwork(SqliteConnection& connection);
    static void Create(SqliteConnection& connection, const RandomState& random);
    static bool Prepare(SqliteConnection& connection, bool existed, const std::filesystem::path& path, const RandomState& random);
};
}
