#include "Schema.h"
#include <stdexcept>

namespace shop {
void Schema::UpgradeNetwork(SqliteConnection& connection)
{
    connection.Execute(R"sql(
DROP VIEW journal_entries;
CREATE TABLE game (
 id INTEGER PRIMARY KEY CHECK(id=1), day INTEGER NOT NULL CHECK(day>=1),
 completed_days INTEGER NOT NULL CHECK(completed_days=day-1), wallet INTEGER NOT NULL CHECK(wallet>=0),
 revision INTEGER NOT NULL CHECK(revision>=1), stage INTEGER NOT NULL CHECK(stage BETWEEN 0 AND 2)
) STRICT;
INSERT INTO game SELECT 1,day,completed_days,wallet,revision,0 FROM shop;
CREATE TABLE points (
 id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 3), name TEXT NOT NULL,
 opened_day INTEGER NOT NULL CHECK(opened_day>=1), cash INTEGER NOT NULL,
 capacity INTEGER NOT NULL CHECK(capacity IN (100,400)), rent INTEGER NOT NULL CHECK(rent IN (5000,15000)),
 revenue INTEGER NOT NULL CHECK(revenue>=0)
) STRICT;
INSERT INTO points SELECT id,'Ларёк № 1',1,cash,capacity,5000,revenue FROM shop;
CREATE TABLE point_products (
 point_id INTEGER NOT NULL REFERENCES points(id), product_id TEXT NOT NULL REFERENCES products(id),
 retail_price INTEGER NOT NULL CHECK(retail_price>0), stock INTEGER NOT NULL CHECK(stock BETWEEN 0 AND 400),
 PRIMARY KEY(point_id,product_id)
) STRICT;
INSERT INTO point_products SELECT 1,id,retail_price,stock FROM products;
CREATE TABLE products_v5 (
 id TEXT PRIMARY KEY, name TEXT NOT NULL, purchase_price INTEGER NOT NULL CHECK(purchase_price>0),
 retail_price INTEGER NOT NULL CHECK(retail_price>=purchase_price), ordinal INTEGER NOT NULL UNIQUE
) STRICT;
INSERT INTO products_v5 VALUES
 ('bread','Хлеб',2000,3500,0),('milk','Молоко',4000,6500,1),('water','Вода',1500,2500,2),
 ('tea','Чай',10000,15000,3),('coffee','Кофе',18000,27000,4),('cookies','Печенье',5000,8000,5),
 ('juice','Сок',4500,7500,6),('rice','Рис',6000,9500,7),('soap','Мыло',3500,6000,8),('noodles','Лапша',2500,4500,9);
DROP TABLE products;
ALTER TABLE products_v5 RENAME TO products;
DROP TRIGGER operations_no_update;
DROP TRIGGER operations_no_delete;
DROP TRIGGER operations_current_model;
CREATE TABLE operations_v5 (
 id INTEGER PRIMARY KEY AUTOINCREMENT, day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES points(id),
 type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 17), source TEXT NOT NULL,
 total INTEGER NOT NULL CHECK(total>=0), cash_before INTEGER NOT NULL, cash_after INTEGER NOT NULL,
 debt_before INTEGER NOT NULL, debt_after INTEGER NOT NULL, reason TEXT NOT NULL,
 cash_delta INTEGER GENERATED ALWAYS AS (cash_after-cash_before) STORED,
 debt_delta INTEGER GENERATED ALWAYS AS (debt_after-debt_before) STORED,
 wallet_before INTEGER NOT NULL, wallet_after INTEGER NOT NULL, command_id TEXT NOT NULL,
 model_version INTEGER NOT NULL CHECK(model_version BETWEEN 2 AND 5)
) STRICT;
INSERT INTO operations_v5(id,day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,wallet_before,wallet_after,command_id,model_version)
 SELECT id,day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,wallet_before,wallet_after,command_id,model_version FROM operations;
DROP TABLE operations;
ALTER TABLE operations_v5 RENAME TO operations;
CREATE INDEX operations_day_order ON operations(day,id);
CREATE INDEX operations_type_day ON operations(type,day,id);
CREATE INDEX operations_point_source ON operations(point_id,source,id);
CREATE INDEX operations_command_group ON operations(command_id,day,point_id,type,id);
CREATE TRIGGER operations_no_update BEFORE UPDATE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER operations_no_delete BEFORE DELETE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER operations_current_model BEFORE INSERT ON operations
 WHEN NEW.model_version<>5 OR NEW.debt_before<>0 OR NEW.debt_after<>0 OR NEW.type=7
 BEGIN SELECT RAISE(ABORT,'invalid current model'); END;
CREATE TABLE network_effects (
 operation_id INTEGER PRIMARY KEY REFERENCES operations(id), related_point_id INTEGER NOT NULL,
 transfer_id TEXT NOT NULL, capacity_before INTEGER NOT NULL, capacity_after INTEGER NOT NULL,
 rent_before INTEGER NOT NULL, rent_after INTEGER NOT NULL, stage_before INTEGER NOT NULL, stage_after INTEGER NOT NULL
) STRICT;
CREATE TRIGGER network_no_update BEFORE UPDATE ON network_effects BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER network_no_delete BEFORE DELETE ON network_effects BEGIN SELECT RAISE(ABORT,'immutable'); END;
DROP TRIGGER commands_no_update;
DROP TRIGGER commands_no_delete;
CREATE TABLE commands_v5 (
 id TEXT PRIMARY KEY, type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 9), product_id TEXT NOT NULL,
 quantity INTEGER NOT NULL, accepted INTEGER NOT NULL CHECK(accepted IN (0,1)), code TEXT NOT NULL,
 message TEXT NOT NULL, operation_id INTEGER REFERENCES operations(id), amount INTEGER NOT NULL, expected_day INTEGER NOT NULL,
 point_id INTEGER NOT NULL CHECK(point_id>=1), enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), target_point_id INTEGER NOT NULL
) STRICT;
INSERT INTO commands_v5 SELECT *,0 FROM commands;
DROP TABLE commands;
ALTER TABLE commands_v5 RENAME TO commands;
CREATE TRIGGER commands_no_update BEFORE UPDATE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_delete BEFORE DELETE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TABLE automation_rules_v5 (
 point_id INTEGER NOT NULL, product_id TEXT NOT NULL,
 enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), threshold INTEGER NOT NULL CHECK(threshold>=0),
 target INTEGER NOT NULL CHECK(target>=threshold AND target<=400), CHECK(enabled=0 OR threshold>=1),
 PRIMARY KEY(point_id,product_id), FOREIGN KEY(point_id,product_id) REFERENCES point_products(point_id,product_id)
) STRICT;
INSERT INTO automation_rules_v5 SELECT * FROM automation_rules;
DROP TABLE automation_rules;
ALTER TABLE automation_rules_v5 RENAME TO automation_rules;
DROP TRIGGER summaries_no_update;
DROP TRIGGER summaries_no_delete;
DROP TRIGGER summary_products_no_update;
DROP TRIGGER summary_products_no_delete;
CREATE TABLE day_summaries_v5 (
 day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES points(id),
 requests INTEGER NOT NULL, purchases_count INTEGER NOT NULL, unfulfilled INTEGER NOT NULL,
 revenue INTEGER NOT NULL, purchases INTEGER NOT NULL, rent INTEGER NOT NULL, result INTEGER NOT NULL,
 cash INTEGER NOT NULL, wallet INTEGER NOT NULL, expansion INTEGER NOT NULL,
 PRIMARY KEY(day,point_id)
) STRICT;
INSERT INTO day_summaries_v5 SELECT *,0 FROM day_summaries;
CREATE TABLE day_summary_products_v5 (
 day INTEGER NOT NULL, product_id TEXT NOT NULL REFERENCES products(id),
 name TEXT NOT NULL, purchase_price INTEGER NOT NULL, retail_price INTEGER NOT NULL, stock INTEGER NOT NULL,
 point_id INTEGER NOT NULL, PRIMARY KEY(day,point_id,product_id),
 FOREIGN KEY(day,point_id) REFERENCES day_summaries(day,point_id)
) STRICT;
INSERT INTO day_summary_products_v5 SELECT *,1 FROM day_summary_products;
DROP TABLE day_summary_products;
DROP TABLE day_summaries;
ALTER TABLE day_summaries_v5 RENAME TO day_summaries;
ALTER TABLE day_summary_products_v5 RENAME TO day_summary_products;
CREATE TRIGGER summaries_no_update BEFORE UPDATE ON day_summaries BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summaries_no_delete BEFORE DELETE ON day_summaries BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summary_products_no_update BEFORE UPDATE ON day_summary_products BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summary_products_no_delete BEFORE DELETE ON day_summary_products BEGIN SELECT RAISE(ABORT,'immutable'); END;
DROP TABLE shop;
CREATE VIEW journal_entries AS
WITH normalized AS (
 SELECT id,day,point_id,type,source,total,
 CASE WHEN model_version=2 THEN cash_before-debt_before ELSE cash_before END AS cash_before,
 CASE WHEN model_version=2 THEN cash_after-debt_after ELSE cash_after END AS cash_after,
 reason,wallet_before,wallet_after,command_id,CASE WHEN model_version=2 THEN 3 ELSE model_version END AS model_version
 FROM operations
), closings AS (
 SELECT command_id,day,point_id,MIN(id) AS first_id,MAX(CASE WHEN type=8 THEN id END) AS closed_id,
 SUM(CASE WHEN type=6 THEN total ELSE 0 END) AS rent
 FROM normalized WHERE type IN (6,7,8) AND command_id<>'' GROUP BY command_id,day,point_id
)
SELECT n.id,n.day,n.point_id,n.type,n.source,
 CASE WHEN g.closed_id IS NOT NULL THEN g.rent ELSE n.total END AS total,
 CASE WHEN g.closed_id IS NOT NULL THEN f.cash_before ELSE n.cash_before END AS cash_before,
 n.cash_after,0 AS debt_before,0 AS debt_after,n.reason,
 CASE WHEN g.closed_id IS NOT NULL THEN f.wallet_before ELSE n.wallet_before END AS wallet_before,
 n.wallet_after,n.command_id,n.model_version,
 n.cash_after-CASE WHEN g.closed_id IS NOT NULL THEN f.cash_before ELSE n.cash_before END AS cash_delta,0 AS debt_delta
FROM normalized n LEFT JOIN closings g ON g.closed_id=n.id LEFT JOIN normalized f ON f.id=g.first_id
WHERE n.type NOT IN (6,7,8) OR n.type=8 OR NOT EXISTS (
 SELECT 1 FROM closings c WHERE c.command_id=n.command_id AND c.day=n.day AND c.point_id=n.point_id AND c.closed_id IS NOT NULL);
)sql");
}

void Schema::MigrateNetwork(SqliteConnection& connection, const std::filesystem::path& path)
{
    std::int64_t suffix = 1;
    std::filesystem::path backup;
    while (true) {
        const auto number = std::to_string(suffix);
        backup = path;
        backup += ".v4.backup-" + number;
        const bool exists = std::filesystem::exists(backup);
        if (!exists) break;
        ++suffix;
    }
    connection.Backup(backup);
    connection.Execute("PRAGMA foreign_keys=OFF");
    connection.Execute("BEGIN IMMEDIATE");
    try {
        UpgradeNetwork(connection);
        CheckForeignKeys(connection);
        SqliteStatement check(connection, "PRAGMA quick_check");
        const bool found = check.Row();
        const auto result = found ? check.Text(0) : "";
        if (result != "ok") throw std::runtime_error("Проверка миграции сети не пройдена.");
        connection.Execute("PRAGMA user_version=5");
        connection.Execute("COMMIT");
    } catch (...) {
        connection.Rollback();
        connection.Execute("PRAGMA foreign_keys=ON");
        throw;
    }
    connection.Execute("PRAGMA foreign_keys=ON");
}
}

namespace shop {
void Schema::CreateNetwork(SqliteConnection& connection) { UpgradeNetwork(connection); }
}
