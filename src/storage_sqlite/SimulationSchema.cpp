#include "Schema.h"
#include <stdexcept>

namespace shop {
void Schema::UpgradeSimulation(SqliteConnection& connection, const RandomState& random)
{
    connection.Execute(R"sql(
DROP VIEW journal_entries;
DROP TRIGGER operations_no_update;
DROP TRIGGER operations_no_delete;
DROP TRIGGER operations_current_model;
DROP TRIGGER commands_no_update;
DROP TRIGGER commands_no_delete;
CREATE TABLE operations_v4 (
 id INTEGER PRIMARY KEY AUTOINCREMENT, day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES shop(id),
 type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 10), source TEXT NOT NULL,
 total INTEGER NOT NULL CHECK(total>=0), cash_before INTEGER NOT NULL, cash_after INTEGER NOT NULL,
 debt_before INTEGER NOT NULL, debt_after INTEGER NOT NULL, reason TEXT NOT NULL,
 cash_delta INTEGER GENERATED ALWAYS AS (cash_after-cash_before) STORED,
 debt_delta INTEGER GENERATED ALWAYS AS (debt_after-debt_before) STORED,
 wallet_before INTEGER NOT NULL, wallet_after INTEGER NOT NULL, command_id TEXT NOT NULL,
 model_version INTEGER NOT NULL CHECK(model_version IN (2,3,4))
) STRICT;
INSERT INTO operations_v4(id,day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,wallet_before,wallet_after,command_id,model_version)
 SELECT id,day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,wallet_before,wallet_after,command_id,model_version FROM operations;
DROP TABLE operations;
ALTER TABLE operations_v4 RENAME TO operations;
CREATE TABLE commands_v4 (
 id TEXT PRIMARY KEY, type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 6), product_id TEXT NOT NULL,
 quantity INTEGER NOT NULL, accepted INTEGER NOT NULL CHECK(accepted IN (0,1)), code TEXT NOT NULL,
 message TEXT NOT NULL, operation_id INTEGER REFERENCES operations(id), amount INTEGER NOT NULL, expected_day INTEGER NOT NULL,
 point_id INTEGER NOT NULL CHECK(point_id>=1), enabled INTEGER NOT NULL CHECK(enabled IN (0,1))
) STRICT;
INSERT INTO commands_v4 SELECT *,1,0 FROM commands;
DROP TABLE commands;
ALTER TABLE commands_v4 RENAME TO commands;
CREATE INDEX operations_day_order ON operations(day,id);
CREATE INDEX operations_type_day ON operations(type,day,id);
CREATE INDEX operations_point_source ON operations(point_id,source,id);
CREATE INDEX operations_command_group ON operations(command_id,day,point_id,type,id);
CREATE TRIGGER operations_no_update BEFORE UPDATE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER operations_no_delete BEFORE DELETE ON operations BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_update BEFORE UPDATE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_delete BEFORE DELETE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER operations_current_model BEFORE INSERT ON operations
 WHEN NEW.model_version<>4 OR NEW.debt_before<>0 OR NEW.debt_after<>0 OR NEW.type=7
 BEGIN SELECT RAISE(ABORT,'invalid current model'); END;
CREATE TABLE automation_rules (
 point_id INTEGER NOT NULL REFERENCES shop(id), product_id TEXT NOT NULL REFERENCES products(id),
 enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), threshold INTEGER NOT NULL CHECK(threshold>=0),
 target INTEGER NOT NULL CHECK(target>=threshold AND target<=100),
 CHECK(enabled=0 OR threshold>=1), PRIMARY KEY(point_id,product_id)
) STRICT;
INSERT INTO automation_rules SELECT 1,id,0,0,0 FROM products;
CREATE TABLE rule_changes (
 operation_id INTEGER PRIMARY KEY REFERENCES operations(id), product_id TEXT NOT NULL REFERENCES products(id), product_name TEXT NOT NULL,
 enabled_before INTEGER NOT NULL CHECK(enabled_before IN (0,1)), threshold_before INTEGER NOT NULL, target_before INTEGER NOT NULL,
 enabled_after INTEGER NOT NULL CHECK(enabled_after IN (0,1)), threshold_after INTEGER NOT NULL, target_after INTEGER NOT NULL
) STRICT;
CREATE INDEX rules_product_operation ON rule_changes(product_id,operation_id);
CREATE TRIGGER rules_no_update BEFORE UPDATE ON rule_changes BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER rules_no_delete BEFORE DELETE ON rule_changes BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TABLE random_state (id INTEGER PRIMARY KEY CHECK(id=1), algorithm TEXT NOT NULL, engine TEXT NOT NULL) STRICT;
CREATE TABLE simulation_jobs (
 id TEXT PRIMARY KEY REFERENCES commands(id), start_day INTEGER NOT NULL CHECK(start_day>=1),
 requested_days INTEGER NOT NULL CHECK(requested_days BETWEEN 1 AND 365),
 completed_days INTEGER NOT NULL CHECK(completed_days BETWEEN 0 AND requested_days),
 status INTEGER NOT NULL CHECK(status BETWEEN 0 AND 6), error TEXT NOT NULL
) STRICT;
INSERT INTO simulation_jobs
 SELECT id,expected_day,1,1,3,'' FROM commands
 WHERE type=4 AND accepted=1 AND expected_day>=1 ORDER BY expected_day,id;
CREATE TABLE day_summaries (
 day INTEGER PRIMARY KEY CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES shop(id),
 requests INTEGER NOT NULL, purchases_count INTEGER NOT NULL, unfulfilled INTEGER NOT NULL,
 revenue INTEGER NOT NULL, purchases INTEGER NOT NULL, rent INTEGER NOT NULL, result INTEGER NOT NULL,
 cash INTEGER NOT NULL, wallet INTEGER NOT NULL
) STRICT;
CREATE TABLE day_summary_products (
 day INTEGER NOT NULL REFERENCES day_summaries(day), product_id TEXT NOT NULL REFERENCES products(id),
 name TEXT NOT NULL, purchase_price INTEGER NOT NULL, retail_price INTEGER NOT NULL, stock INTEGER NOT NULL,
 PRIMARY KEY(day,product_id)
) STRICT;
CREATE TRIGGER summaries_no_update BEFORE UPDATE ON day_summaries BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summaries_no_delete BEFORE DELETE ON day_summaries BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summary_products_no_update BEFORE UPDATE ON day_summary_products BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summary_products_no_delete BEFORE DELETE ON day_summary_products BEGIN SELECT RAISE(ABORT,'immutable'); END;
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
    SqliteStatement insert(connection, "INSERT INTO random_state VALUES(1,?,?)");
    insert.Bind(1, random.algorithm);
    insert.Bind(2, random.engine);
    insert.Done();
}

void Schema::MigrateSimulation(SqliteConnection& connection, const std::filesystem::path& path, const RandomState& random)
{
    std::int64_t suffix = 1;
    std::filesystem::path backup;
    while (true) {
        const auto number = std::to_string(suffix);
        backup = path;
        backup += ".v3.backup-" + number;
        const bool exists = std::filesystem::exists(backup);
        if (!exists) break;
        ++suffix;
    }
    connection.Backup(backup);
    connection.Execute("PRAGMA foreign_keys=OFF");
    connection.Execute("BEGIN IMMEDIATE");
    try {
        UpgradeSimulation(connection, random);
        CheckForeignKeys(connection);
        {
            SqliteStatement check(connection, "PRAGMA quick_check");
            const bool found = check.Row();
            const auto value = found ? check.Text(0) : "";
            if (value != "ok") throw std::runtime_error("Проверка миграции Шага 3 не пройдена. Изменения отменены.");
        }
        connection.Execute("PRAGMA user_version=4");
        connection.Execute("COMMIT");
    } catch (...) {
        connection.Rollback();
        connection.Execute("PRAGMA foreign_keys=ON");
        throw;
    }
    connection.Execute("PRAGMA foreign_keys=ON");
}
}
