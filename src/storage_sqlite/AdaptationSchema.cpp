#include "Schema.h"

namespace shop {
void Schema::CreateAdaptation(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE adaptation_settings (id INTEGER PRIMARY KEY CHECK(id=1), enabled INTEGER NOT NULL CHECK(enabled IN (0,1)), revision INTEGER NOT NULL CHECK(revision>=1)) STRICT;
INSERT INTO adaptation_settings VALUES(1,0,1);
CREATE TABLE demand_parameters (
 point_id INTEGER NOT NULL, product_id TEXT NOT NULL, average REAL NOT NULL CHECK(average>=0),
 coefficient REAL NOT NULL CHECK(coefficient BETWEEN 0.5 AND 2), suitable_days INTEGER NOT NULL CHECK(suitable_days>=0),
 last_day INTEGER NOT NULL CHECK(last_day>=0), PRIMARY KEY(point_id,product_id),
 FOREIGN KEY(point_id,product_id) REFERENCES point_products(point_id,product_id)
) STRICT;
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
)sql");
}
}
