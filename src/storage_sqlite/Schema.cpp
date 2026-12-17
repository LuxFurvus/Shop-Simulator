#include "Schema.h"
#include <stdexcept>

namespace shop {
void Schema::CreateLegacy(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE shop (
 id INTEGER PRIMARY KEY CHECK(id=1), cash INTEGER NOT NULL CHECK(cash>=0),
 debt INTEGER NOT NULL CHECK(debt>=0), capacity INTEGER NOT NULL CHECK(capacity=100),
 day INTEGER NOT NULL CHECK(day>=1), completed_days INTEGER NOT NULL CHECK(completed_days>=0 AND completed_days=day-1),
 revenue INTEGER NOT NULL CHECK(revenue>=0), revision INTEGER NOT NULL CHECK(revision>=1),
 wallet INTEGER NOT NULL CHECK(wallet>=0)
) STRICT;
CREATE TABLE products (
 id TEXT PRIMARY KEY, name TEXT NOT NULL, purchase_price INTEGER NOT NULL CHECK(purchase_price>0),
 retail_price INTEGER NOT NULL CHECK(retail_price>=purchase_price), stock INTEGER NOT NULL CHECK(stock BETWEEN 0 AND 100)
) STRICT;
CREATE TABLE operations (
 id INTEGER PRIMARY KEY AUTOINCREMENT, day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES shop(id),
 type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 8), source TEXT NOT NULL,
 total INTEGER NOT NULL CHECK(total>=0), cash_before INTEGER NOT NULL, cash_after INTEGER NOT NULL,
 debt_before INTEGER NOT NULL, debt_after INTEGER NOT NULL, reason TEXT NOT NULL,
 cash_delta INTEGER GENERATED ALWAYS AS (cash_after-cash_before) STORED,
 debt_delta INTEGER GENERATED ALWAYS AS (debt_after-debt_before) STORED,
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
 id TEXT PRIMARY KEY, type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 4), product_id TEXT NOT NULL,
 quantity INTEGER NOT NULL, accepted INTEGER NOT NULL CHECK(accepted IN (0,1)), code TEXT NOT NULL,
 message TEXT NOT NULL, operation_id INTEGER REFERENCES operations(id),
 amount INTEGER NOT NULL, expected_day INTEGER NOT NULL
) STRICT;
CREATE TABLE command_operations (
 command_id TEXT NOT NULL REFERENCES commands(id), operation_id INTEGER NOT NULL REFERENCES operations(id),
 PRIMARY KEY(command_id,operation_id)
) STRICT;
CREATE INDEX operations_day_order ON operations(day,id);
CREATE INDEX operations_type_day ON operations(type,day,id);
CREATE INDEX operations_point_source ON operations(point_id,source,id);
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

void Schema::CheckForeignKeys(SqliteConnection& connection)
{
    SqliteStatement query(connection, "PRAGMA foreign_key_check");
    const bool invalid = query.Row();
    if (invalid) throw std::runtime_error("В сохранении нарушены связи данных. Миграция отменена.");
}

void Schema::Migrate(SqliteConnection& connection, const std::filesystem::path& path)
{
    std::int64_t suffix = 1;
    std::filesystem::path backup;
    while (true) {
        const auto number = std::to_string(suffix);
        backup = path;
        backup += ".v1.backup-" + number;
        const bool exists = std::filesystem::exists(backup);
        if (!exists) break;
        ++suffix;
    }
    connection.Backup(backup);
    connection.Execute("PRAGMA foreign_keys=OFF");
    connection.Execute("BEGIN IMMEDIATE");
    try {
        connection.Execute(R"sql(
DROP TRIGGER operations_no_update;
DROP TRIGGER operations_no_delete;
DROP TRIGGER lines_no_update;
DROP TRIGGER lines_no_delete;
DROP TRIGGER commands_no_update;
DROP TRIGGER commands_no_delete;
ALTER TABLE shop RENAME TO shop_v1;
ALTER TABLE products RENAME TO products_v1;
ALTER TABLE operations RENAME TO operations_v1;
ALTER TABLE operation_lines RENAME TO operation_lines_v1;
ALTER TABLE commands RENAME TO commands_v1;
)sql");
        CreateLegacy(connection);
        connection.Execute(R"sql(
INSERT INTO shop SELECT id,cash,debt,capacity,day,completed_days,revenue,revision,0 FROM shop_v1;
INSERT INTO products SELECT * FROM products_v1;
INSERT INTO operations(id,day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,wallet_before,wallet_after,command_id)
 SELECT id,day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,0,0,'' FROM operations_v1;
INSERT INTO operation_lines(operation_id,product_id,product_name,quantity,price,stock_before,stock_after)
 SELECT operation_id,product_id,product_name,quantity,price,stock_before,stock_after FROM operation_lines_v1;
INSERT INTO commands SELECT id,type,product_id,quantity,accepted,code,message,operation_id,0,0 FROM commands_v1;
INSERT INTO command_operations SELECT id,operation_id FROM commands_v1 WHERE operation_id IS NOT NULL;
DROP TABLE commands_v1;
DROP TABLE operation_lines_v1;
DROP TABLE operations_v1;
DROP TABLE products_v1;
DROP TABLE shop_v1;
)sql");
        CheckForeignKeys(connection);
        {
            SqliteStatement check(connection, "PRAGMA quick_check");
            const bool found = check.Row();
            const auto result = found ? check.Text(0) : "";
            if (result != "ok") throw std::runtime_error("Проверка миграции не пройдена. Исходное сохранение восстановлено.");
        }
        connection.Execute("PRAGMA user_version=2");
        connection.Execute("COMMIT");
    } catch (...) {
        connection.Rollback();
        connection.Execute("PRAGMA foreign_keys=ON");
        throw;
    }
    connection.Execute("PRAGMA foreign_keys=ON");
}

bool Schema::Prepare(SqliteConnection& connection, bool existed, const std::filesystem::path& path, const RandomState& random)
{
    {
        SqliteStatement check(connection, "PRAGMA quick_check");
        const bool found = check.Row();
        const auto integrity = found ? check.Text(0) : "";
        if (integrity != "ok") throw std::runtime_error("Сохранение повреждено. Исходный файл не заменён новой игрой.");
    }
    std::int64_t version = -1;
    {
        SqliteStatement query(connection, "PRAGMA user_version");
        const bool found = query.Row();
        version = found ? query.Integer(0) : -1;
    }
    if ((existed && version != 1 && version != 2 && version != 3 && version != 4 && version != 5 && version != 6) || (!existed && version != 0)) {
        throw std::runtime_error("Версия сохранения не поддерживается. База не изменена.");
    }
    if (version == 1) Migrate(connection, path);
    if (version == 1 || version == 2) MigrateCash(connection, path);
    if (existed && version < 4) MigrateSimulation(connection, path, random);
    if (existed && version < 5) MigrateNetwork(connection, path);
    if (existed && version < 6) MigrateAdaptation(connection, path);
    connection.Execute("PRAGMA foreign_keys=ON");
    connection.Execute("PRAGMA journal_mode=WAL");
    connection.Execute("PRAGMA synchronous=FULL");
    if (existed) CheckForeignKeys(connection);
    return !existed;
}
}

namespace shop {
void Schema::Create(SqliteConnection& connection, const RandomState& random)
{
    CreateLegacy(connection);
    UpgradeCash(connection);
    UpgradeSimulation(connection, random);
}

void Schema::UpgradeCash(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE shop_v3 (
 id INTEGER PRIMARY KEY CHECK(id=1), cash INTEGER NOT NULL,
 capacity INTEGER NOT NULL CHECK(capacity=100),
 day INTEGER NOT NULL CHECK(day>=1), completed_days INTEGER NOT NULL CHECK(completed_days>=0 AND completed_days=day-1),
 revenue INTEGER NOT NULL CHECK(revenue>=0), revision INTEGER NOT NULL CHECK(revision>=1),
 wallet INTEGER NOT NULL CHECK(wallet>=0)
) STRICT;
INSERT INTO shop_v3 SELECT id,cash-debt,capacity,day,completed_days,revenue,revision,wallet FROM shop;
DROP TABLE shop;
ALTER TABLE shop_v3 RENAME TO shop;
ALTER TABLE operations ADD COLUMN model_version INTEGER NOT NULL DEFAULT 2 CHECK(model_version IN (2,3));
CREATE INDEX operations_command_group ON operations(command_id,day,point_id,type,id);
CREATE TRIGGER operations_current_model BEFORE INSERT ON operations
 WHEN NEW.model_version<>3 OR NEW.debt_before<>0 OR NEW.debt_after<>0 OR NEW.type=7
 BEGIN SELECT RAISE(ABORT,'invalid current money model'); END;
CREATE VIEW journal_entries AS
WITH normalized AS (
 SELECT id,day,point_id,type,source,total,
 CASE WHEN model_version=2 THEN cash_before-debt_before ELSE cash_before END AS cash_before,
 CASE WHEN model_version=2 THEN cash_after-debt_after ELSE cash_after END AS cash_after,
 reason,wallet_before,wallet_after,command_id
 FROM operations
), closings AS (
 SELECT command_id,day,point_id,MIN(id) AS first_id,
 MAX(CASE WHEN type=8 THEN id END) AS closed_id,
 SUM(CASE WHEN type=6 THEN total ELSE 0 END) AS rent
 FROM normalized WHERE type IN (6,7,8) AND command_id<>''
 GROUP BY command_id,day,point_id
), entries AS (
 SELECT n.id,n.day,n.point_id,n.type,n.source,
 CASE WHEN g.closed_id IS NOT NULL THEN g.rent ELSE n.total END AS total,
 CASE WHEN g.closed_id IS NOT NULL THEN f.cash_before ELSE n.cash_before END AS cash_before,
 n.cash_after,0 AS debt_before,0 AS debt_after,n.reason,
 CASE WHEN g.closed_id IS NOT NULL THEN f.wallet_before ELSE n.wallet_before END AS wallet_before,
 n.wallet_after,n.command_id,3 AS model_version
 FROM normalized n LEFT JOIN closings g ON g.closed_id=n.id
 LEFT JOIN normalized f ON f.id=g.first_id
 WHERE n.type NOT IN (6,7,8) OR n.type=8 OR NOT EXISTS (
 SELECT 1 FROM closings c WHERE c.command_id=n.command_id AND c.day=n.day
 AND c.point_id=n.point_id AND c.closed_id IS NOT NULL)
)
SELECT *,cash_after-cash_before AS cash_delta,0 AS debt_delta FROM entries;
)sql");
}

void Schema::MigrateCash(SqliteConnection& connection, const std::filesystem::path& path)
{
    std::int64_t suffix = 1;
    std::filesystem::path backup;
    while (true) {
        const auto number = std::to_string(suffix);
        backup = path;
        backup += ".v2.backup-" + number;
        const bool exists = std::filesystem::exists(backup);
        if (!exists) break;
        ++suffix;
    }
    connection.Backup(backup);
    connection.Execute("PRAGMA foreign_keys=OFF");
    connection.Execute("BEGIN IMMEDIATE");
    try {
        UpgradeCash(connection);
        CheckForeignKeys(connection);
        {
            SqliteStatement check(connection, "PRAGMA quick_check");
            const bool found = check.Row();
            const auto result = found ? check.Text(0) : "";
            if (result != "ok") throw std::runtime_error("Проверка миграции денежной модели не пройдена. Запуск остановлен.");
        }
        connection.Execute("PRAGMA user_version=3");
        connection.Execute("COMMIT");
    } catch (...) {
        connection.Rollback();
        connection.Execute("PRAGMA foreign_keys=ON");
        throw;
    }
    connection.Execute("PRAGMA foreign_keys=ON");
}
}
