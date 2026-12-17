#include "Schema.h"
#include <stdexcept>

namespace shop {
void Schema::CreateCore(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE operations (
 id INTEGER PRIMARY KEY AUTOINCREMENT, day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES points(id),
 type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 16), source TEXT NOT NULL,
 total INTEGER NOT NULL CHECK(total>=0), cash_before INTEGER NOT NULL, cash_after INTEGER NOT NULL, reason TEXT NOT NULL,
 cash_delta INTEGER GENERATED ALWAYS AS (cash_after-cash_before) STORED,
 wallet_before INTEGER NOT NULL, wallet_after INTEGER NOT NULL, command_id TEXT NOT NULL
) STRICT;
CREATE TABLE operation_lines (
 operation_id INTEGER PRIMARY KEY REFERENCES operations(id), product_id TEXT NOT NULL REFERENCES products(id),
 product_name TEXT NOT NULL, quantity INTEGER NOT NULL CHECK(quantity>0), price INTEGER NOT NULL CHECK(price>0),
 stock_before INTEGER NOT NULL, stock_after INTEGER NOT NULL,
 stock_delta INTEGER GENERATED ALWAYS AS (stock_after-stock_before) STORED
) STRICT;
CREATE TABLE price_changes (
 operation_id INTEGER PRIMARY KEY REFERENCES operations(id), product_id TEXT NOT NULL REFERENCES products(id),
 product_name TEXT NOT NULL, price_before INTEGER NOT NULL CHECK(price_before>0), price_after INTEGER NOT NULL CHECK(price_after>0)
) STRICT;
CREATE TABLE commands (
 id TEXT PRIMARY KEY, type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 11), product_id TEXT NOT NULL,
 quantity INTEGER NOT NULL, accepted INTEGER NOT NULL CHECK(accepted IN (0,1)), code TEXT NOT NULL,
 message TEXT NOT NULL, operation_id INTEGER REFERENCES operations(id), amount INTEGER NOT NULL, expected_day INTEGER NOT NULL,
 point_id INTEGER NOT NULL CHECK(point_id>=1), enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), target_point_id INTEGER NOT NULL
) STRICT;
CREATE TABLE command_operations (
 command_id TEXT NOT NULL REFERENCES commands(id), operation_id INTEGER NOT NULL REFERENCES operations(id),
 PRIMARY KEY(command_id,operation_id)
) STRICT;
CREATE INDEX operations_day_order ON operations(day,id);
CREATE INDEX operations_type_day ON operations(type,day,id);
CREATE INDEX operations_point_source ON operations(point_id,source,id);
CREATE INDEX operations_command_group ON operations(command_id,day,point_id,type,id);
CREATE INDEX lines_product_operation ON operation_lines(product_id,operation_id);
CREATE INDEX prices_product_operation ON price_changes(product_id,operation_id);
CREATE TRIGGER operations_no_update BEFORE UPDATE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER operations_no_delete BEFORE DELETE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER lines_no_update BEFORE UPDATE ON operation_lines BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER lines_no_delete BEFORE DELETE ON operation_lines BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER prices_no_update BEFORE UPDATE ON price_changes BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER prices_no_delete BEFORE DELETE ON price_changes BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_update BEFORE UPDATE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_delete BEFORE DELETE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER command_operations_no_update BEFORE UPDATE ON command_operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER command_operations_no_delete BEFORE DELETE ON command_operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
)sql");
}

void Schema::CreateJournal(SqliteConnection& connection)
{
    const auto rentType = static_cast<std::int64_t>(OperationType::RentAccrued);
    const auto closedType = static_cast<std::int64_t>(OperationType::DayClosed);
    const auto rent = std::to_string(rentType);
    const auto closed = std::to_string(closedType);
    const std::string sql = R"sql(CREATE VIEW journal_entries AS
WITH kinds AS (SELECT )sql" + rent + " AS rent, " + closed + R"sql( AS closed), closings AS (
 SELECT command_id,day,point_id,MIN(id) AS first_id,
 MAX(CASE WHEN type=k.closed THEN id END) AS closed_id,
 SUM(CASE WHEN type=k.rent THEN total ELSE 0 END) AS rent
 FROM operations CROSS JOIN kinds k WHERE type IN (k.rent,k.closed)
 GROUP BY command_id,day,point_id
)
SELECT n.id,n.day,n.point_id,n.type,n.source,
 CASE WHEN g.closed_id IS NOT NULL THEN g.rent ELSE n.total END AS total,
 CASE WHEN g.closed_id IS NOT NULL THEN f.cash_before ELSE n.cash_before END AS cash_before,
 n.cash_after,n.reason,
 CASE WHEN g.closed_id IS NOT NULL THEN f.wallet_before ELSE n.wallet_before END AS wallet_before,
 n.wallet_after,n.command_id,
 n.cash_after-CASE WHEN g.closed_id IS NOT NULL THEN f.cash_before ELSE n.cash_before END AS cash_delta
FROM operations n CROSS JOIN kinds k LEFT JOIN closings g ON g.closed_id=n.id
LEFT JOIN operations f ON f.id=g.first_id
WHERE n.type<>k.rent OR NOT EXISTS (
 SELECT 1 FROM closings c WHERE c.command_id=n.command_id AND c.day=n.day
 AND c.point_id=n.point_id AND c.closed_id IS NOT NULL);
)sql";
    const auto* text = sql.c_str();
    connection.Execute(text);
}

void Schema::Create(SqliteConnection& connection)
{
    CreateNetwork(connection);
    CreateCore(connection);
    CreateSimulation(connection);
    CreateAdaptation(connection);
    CreateJournal(connection);
    connection.Execute("PRAGMA application_id=0x53535031");
    connection.Execute("PRAGMA user_version=1");
}

void Schema::Validate(SqliteConnection& connection)
{
    {
        SqliteStatement marker(connection, "PRAGMA application_id");
        const bool found = marker.Row();
        const auto value = found ? marker.Integer(0) : 0;
        SqliteStatement format(connection, "PRAGMA user_version");
        const bool hasFormat = format.Row();
        const auto formatValue = hasFormat ? format.Integer(0) : 0;
        if (value != 0x53535031 || formatValue != 1) {
            throw std::runtime_error("Формат ShopSimulator.db не поддерживается. Для новой игры переместите существующее сохранение из папки приложения");
        }
    }
    {
        SqliteStatement check(connection, "PRAGMA quick_check");
        const bool found = check.Row();
        const auto integrity = found ? check.Text(0) : "";
        if (integrity != "ok") throw std::runtime_error("Сохранение повреждено. Исходный файл не заменён новой игрой.");
    }
    SqliteStatement keys(connection, "PRAGMA foreign_key_check");
    const bool invalid = keys.Row();
    if (invalid) throw std::runtime_error("В сохранении нарушены связи данных. Запуск остановлен.");
}
}
