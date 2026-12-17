#include "Schema.h"

namespace shop {
void Schema::CreateSimulation(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE automation_rules (
 point_id INTEGER NOT NULL, product_id TEXT NOT NULL,
 enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), threshold INTEGER NOT NULL CHECK(threshold>=0),
 target INTEGER NOT NULL CHECK(target>=threshold AND target<=400), CHECK(enabled=0 OR threshold>=1),
 PRIMARY KEY(point_id,product_id), FOREIGN KEY(point_id,product_id) REFERENCES point_products(point_id,product_id)
) STRICT;
CREATE TABLE rule_changes (
 operation_id INTEGER PRIMARY KEY REFERENCES operations(id), product_id TEXT NOT NULL REFERENCES products(id), product_name TEXT NOT NULL,
 enabled_before INTEGER NOT NULL CHECK(enabled_before IN (0,1)), threshold_before INTEGER NOT NULL, target_before INTEGER NOT NULL,
 enabled_after INTEGER NOT NULL CHECK(enabled_after IN (0,1)), threshold_after INTEGER NOT NULL, target_after INTEGER NOT NULL
) STRICT;
CREATE INDEX rules_product_operation ON rule_changes(product_id,operation_id);
CREATE TRIGGER rules_no_update BEFORE UPDATE ON rule_changes BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER rules_no_delete BEFORE DELETE ON rule_changes BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TABLE random_state (id INTEGER PRIMARY KEY CHECK(id=1), engine TEXT NOT NULL) STRICT;
CREATE TABLE simulation_jobs (
 id TEXT PRIMARY KEY REFERENCES commands(id), start_day INTEGER NOT NULL CHECK(start_day>=1),
 requested_days INTEGER NOT NULL CHECK(requested_days BETWEEN 1 AND 365),
 completed_days INTEGER NOT NULL CHECK(completed_days BETWEEN 0 AND requested_days),
 status INTEGER NOT NULL CHECK(status BETWEEN 0 AND 6), error TEXT NOT NULL
) STRICT;
CREATE TABLE day_summaries (
 day INTEGER NOT NULL CHECK(day>=1), point_id INTEGER NOT NULL REFERENCES points(id),
 requests INTEGER NOT NULL, purchases_count INTEGER NOT NULL, unfulfilled INTEGER NOT NULL,
 revenue INTEGER NOT NULL, purchases INTEGER NOT NULL, rent INTEGER NOT NULL, result INTEGER NOT NULL,
 cash INTEGER NOT NULL, wallet INTEGER NOT NULL, expansion INTEGER NOT NULL,
 PRIMARY KEY(day,point_id)
) STRICT;
CREATE TABLE day_summary_products (
 day INTEGER NOT NULL, product_id TEXT NOT NULL REFERENCES products(id),
 name TEXT NOT NULL, purchase_price INTEGER NOT NULL, retail_price INTEGER NOT NULL, stock INTEGER NOT NULL,
 point_id INTEGER NOT NULL, PRIMARY KEY(day,point_id,product_id),
 FOREIGN KEY(day,point_id) REFERENCES day_summaries(day,point_id)
) STRICT;
CREATE TRIGGER summaries_no_update BEFORE UPDATE ON day_summaries BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summaries_no_delete BEFORE DELETE ON day_summaries BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summary_products_no_update BEFORE UPDATE ON day_summary_products BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER summary_products_no_delete BEFORE DELETE ON day_summary_products BEGIN SELECT RAISE(ABORT,'immutable'); END;
)sql");
}
}
