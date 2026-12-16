#pragma once
#include "SqliteConnection.h"

namespace shop {
class Schema {
public:
    static void Create(SqliteConnection& connection);
    static bool Prepare(SqliteConnection& connection, bool existed);
};
}
