#pragma once
#include "SqliteConnection.h"
#include <shop/Contracts.h>

namespace shop {
class Schema {
private:
    static void CreateCore(SqliteConnection& connection);
    static void CreateNetwork(SqliteConnection& connection);
    static void CreateSimulation(SqliteConnection& connection);
    static void CreateAdaptation(SqliteConnection& connection);
    static void CreateJournal(SqliteConnection& connection);
public:
    static void Create(SqliteConnection& connection);
    static void Validate(SqliteConnection& connection);
};
}
