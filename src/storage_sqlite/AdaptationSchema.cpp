#include "Schema.h"
#include <stdexcept>

namespace shop {
void Schema::CreateAdaptation(SqliteConnection& connection)
{
    connection.Execute(R"sql(
DROP TRIGGER commands_no_update;
DROP TRIGGER commands_no_delete;
CREATE TABLE commands_v6 (
 id TEXT PRIMARY KEY, type INTEGER NOT NULL CHECK(type BETWEEN 0 AND 11), product_id TEXT NOT NULL,
 quantity INTEGER NOT NULL, accepted INTEGER NOT NULL CHECK(accepted IN (0,1)), code TEXT NOT NULL,
 message TEXT NOT NULL, operation_id INTEGER REFERENCES operations(id), amount INTEGER NOT NULL, expected_day INTEGER NOT NULL,
 point_id INTEGER NOT NULL CHECK(point_id>=1), enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), target_point_id INTEGER NOT NULL
) STRICT;
INSERT INTO commands_v6 SELECT * FROM commands;
DROP TABLE commands;
ALTER TABLE commands_v6 RENAME TO commands;
CREATE TRIGGER commands_no_update BEFORE UPDATE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER commands_no_delete BEFORE DELETE ON commands BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TABLE adaptation_settings (id INTEGER PRIMARY KEY CHECK(id=1), enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), revision INTEGER NOT NULL CHECK(revision>=1)) STRICT;
INSERT INTO adaptation_settings VALUES(1,0,1);
CREATE TABLE demand_parameters (
 point_id INTEGER NOT NULL, product_id TEXT NOT NULL, average REAL NOT NULL CHECK(average>=0),
 coefficient REAL NOT NULL CHECK(coefficient BETWEEN 0.5 AND 2), suitable_days INTEGER NOT NULL CHECK(suitable_days>=0),
 last_day INTEGER NOT NULL CHECK(last_day>=0), PRIMARY KEY(point_id,product_id),
 FOREIGN KEY(point_id,product_id) REFERENCES point_products(point_id,product_id)
) STRICT;
INSERT INTO demand_parameters SELECT point_id,product_id,10.0,1.0,0,0 FROM point_products;
CREATE TABLE demand_days (
 day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL, product_id TEXT NOT NULL, product_name TEXT NOT NULL,
 enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), algorithm TEXT NOT NULL,
 manual_sales INTEGER NOT NULL CHECK(manual_sales>=0), simulated_sales INTEGER NOT NULL CHECK(simulated_sales>=0),
 requests INTEGER NOT NULL CHECK(requests>=simulated_sales), starting_stock INTEGER NOT NULL CHECK(starting_stock>=0),
 exhausted_operation_id INTEGER REFERENCES operations(id), suitable INTEGER NOT NULL CHECK(suitable IN (0,1)), reason TEXT NOT NULL,
 weight REAL NOT NULL CHECK(weight BETWEEN 0.5 AND 2), probability REAL NOT NULL CHECK(probability>0 AND probability<=1),
 expected_requests REAL NOT NULL CHECK(expected_requests>0),
 average_before REAL NOT NULL CHECK(average_before>=0), coefficient_before REAL NOT NULL CHECK(coefficient_before BETWEEN 0.5 AND 2),
 days_before INTEGER NOT NULL CHECK(days_before>=0), last_day_before INTEGER NOT NULL CHECK(last_day_before>=0),
 average_after REAL NOT NULL CHECK(average_after>=0), coefficient_after REAL NOT NULL CHECK(coefficient_after BETWEEN 0.5 AND 2),
 days_after INTEGER NOT NULL CHECK(days_after>=0),
 PRIMARY KEY(day,point_id,product_id), FOREIGN KEY(point_id,product_id) REFERENCES point_products(point_id,product_id)
) STRICT;
CREATE INDEX demand_days_latest ON demand_days(point_id,product_id,day DESC);
CREATE INDEX demand_days_point_day ON demand_days(point_id,day DESC);
CREATE TRIGGER demand_days_no_update BEFORE UPDATE ON demand_days BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER demand_days_no_delete BEFORE DELETE ON demand_days BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TABLE adaptation_events (
 command_id TEXT PRIMARY KEY REFERENCES commands(id) DEFERRABLE INITIALLY DEFERRED, day INTEGER NOT NULL, reset INTEGER NOT NULL CHECK(reset IN (0,1)),
 enabled_before INTEGER NOT NULL CHECK(enabled_before IN (0,1)), enabled_after INTEGER NOT NULL CHECK(enabled_after IN (0,1))
) STRICT;
CREATE TRIGGER adaptation_events_no_update BEFORE UPDATE ON adaptation_events BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER adaptation_events_no_delete BEFORE DELETE ON adaptation_events BEGIN SELECT RAISE(ABORT,'immutable'); END;
PRAGMA user_version=6;
)sql");
}

void Schema::MigrateAdaptation(SqliteConnection& connection, const std::filesystem::path& path)
{
    std::int64_t suffix = 1;
    std::filesystem::path backup;
    while (true) {
        const auto number = std::to_string(suffix);
        backup = path;
        backup += ".v5.backup-" + number;
        const bool exists = std::filesystem::exists(backup);
        if (!exists) break;
        ++suffix;
    }
    connection.Backup(backup);
    connection.Execute("PRAGMA foreign_keys=OFF");
    connection.Execute("BEGIN IMMEDIATE");
    try {
        CreateAdaptation(connection);
        CheckForeignKeys(connection);
        {
            SqliteStatement check(connection, "PRAGMA quick_check");
            const bool found = check.Row();
            const auto result = found ? check.Text(0) : "";
            if (result != "ok") throw std::runtime_error("Проверка миграции адаптации не пройдена.");
        }
        connection.Execute("COMMIT");
    } catch (...) {
        connection.Rollback();
        connection.Execute("PRAGMA foreign_keys=ON");
        throw;
    }
    connection.Execute("PRAGMA foreign_keys=ON");
}
}
