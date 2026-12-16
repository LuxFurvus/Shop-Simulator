#include "Schema.h"
#include <stdexcept>

namespace shop {
void Schema::Create(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE shop (
    id INTEGER PRIMARY KEY CHECK(id=1), cash INTEGER NOT NULL CHECK(cash>=0),
    debt INTEGER NOT NULL CHECK(debt>=0), capacity INTEGER NOT NULL CHECK(capacity=100),
    day INTEGER NOT NULL CHECK(day=1), completed_days INTEGER NOT NULL CHECK(completed_days=0),
    revenue INTEGER NOT NULL CHECK(revenue>=0), revision INTEGER NOT NULL CHECK(revision>=1)
) STRICT;
CREATE TABLE products (
    id TEXT PRIMARY KEY, name TEXT NOT NULL, purchase_price INTEGER NOT NULL CHECK(purchase_price>0),
    retail_price INTEGER NOT NULL CHECK(retail_price>0), stock INTEGER NOT NULL CHECK(stock BETWEEN 0 AND 100)
) STRICT;
CREATE TABLE operations (
    id INTEGER PRIMARY KEY AUTOINCREMENT, day INTEGER NOT NULL, point_id INTEGER NOT NULL REFERENCES shop(id),
    type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 3), source TEXT NOT NULL,
    total INTEGER NOT NULL CHECK(total>=0), cash_before INTEGER NOT NULL, cash_after INTEGER NOT NULL,
    debt_before INTEGER NOT NULL, debt_after INTEGER NOT NULL, reason TEXT NOT NULL,
    cash_delta INTEGER GENERATED ALWAYS AS (cash_after-cash_before) STORED,
    debt_delta INTEGER GENERATED ALWAYS AS (debt_after-debt_before) STORED
) STRICT;
CREATE TABLE operation_lines (
    operation_id INTEGER PRIMARY KEY REFERENCES operations(id), product_id TEXT NOT NULL REFERENCES products(id),
    product_name TEXT NOT NULL, quantity INTEGER NOT NULL CHECK(quantity>0), price INTEGER NOT NULL CHECK(price>0),
    stock_before INTEGER NOT NULL, stock_after INTEGER NOT NULL,
    stock_delta INTEGER GENERATED ALWAYS AS (stock_after-stock_before) STORED
) STRICT;
CREATE TABLE commands (
    id TEXT PRIMARY KEY, type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 1), product_id TEXT NOT NULL,
    quantity INTEGER NOT NULL, accepted INTEGER NOT NULL CHECK(accepted IN (0,1)), code TEXT NOT NULL,
    message TEXT NOT NULL, operation_id INTEGER REFERENCES operations(id)
) STRICT;
CREATE TRIGGER operations_no_update BEFORE UPDATE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER operations_no_delete BEFORE DELETE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER lines_no_update BEFORE UPDATE ON operation_lines BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER lines_no_delete BEFORE DELETE ON operation_lines BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_update BEFORE UPDATE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_delete BEFORE DELETE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
PRAGMA user_version=1;
)sql");
}

bool Schema::Prepare(SqliteConnection& connection, bool existed)
{
    std::string integrity;
    {
        SqliteStatement check(connection, "PRAGMA quick_check");
        const bool hasCheck = check.Row();
        integrity = hasCheck ? check.Text(0) : "";
    }
    if (integrity != "ok") {
        throw std::runtime_error("Сохранение повреждено. Исходный файл не заменён новой игрой.");
    }
    std::int64_t version = -1;
    {
        SqliteStatement versionQuery(connection, "PRAGMA user_version");
        const bool hasVersion = versionQuery.Row();
        version = hasVersion ? versionQuery.Integer(0) : -1;
    }
    if (existed && version != 1) {
        // Future migrations enter here: back up the closed source database before changing its schema.
        throw std::runtime_error("Версия сохранения не поддерживается. База не изменена; используйте подходящую версию приложения.");
    }
    if (!existed && version != 0) {
        throw std::runtime_error("Неожиданная версия нового сохранения.");
    }
    connection.Execute("PRAGMA foreign_keys=ON");
    connection.Execute("PRAGMA journal_mode=DELETE");
    connection.Execute("PRAGMA synchronous=FULL");
    return !existed;
}
}
