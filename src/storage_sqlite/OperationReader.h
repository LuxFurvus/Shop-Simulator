#pragma once
#include "SqliteConnection.h"
#include <shop/Contracts.h>

namespace shop {
class OperationReader {
public:
    static std::string Select();
    static std::string JournalSelect();
    static Operation Read(SqliteStatement& query);
};
}
