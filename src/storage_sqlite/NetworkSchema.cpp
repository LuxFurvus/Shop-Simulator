#include "Schema.h"

namespace shop {
void Schema::CreateNetwork(SqliteConnection& connection)
{
    connection.Execute(R"sql(
CREATE TABLE game (
 id INTEGER PRIMARY KEY CHECK(id=1), day INTEGER NOT NULL CHECK(day>=1),
 completed_days INTEGER NOT NULL CHECK(completed_days=day-1), wallet INTEGER NOT NULL CHECK(wallet>=0),
 revision INTEGER NOT NULL CHECK(revision>=1), stage INTEGER NOT NULL CHECK(stage BETWEEN 0 AND 2)
) STRICT;
CREATE TABLE points (
 id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 3), name TEXT NOT NULL,
 opened_day INTEGER NOT NULL CHECK(opened_day>=1), cash INTEGER NOT NULL,
 capacity INTEGER NOT NULL CHECK(capacity IN (100,400)), rent INTEGER NOT NULL CHECK(rent IN (5000,15000)),
 revenue INTEGER NOT NULL CHECK(revenue>=0)
) STRICT;
CREATE TABLE products (
 id TEXT PRIMARY KEY, name TEXT NOT NULL, purchase_price INTEGER NOT NULL CHECK(purchase_price>0),
 retail_price INTEGER NOT NULL CHECK(retail_price>=purchase_price AND retail_price-purchase_price<=purchase_price),
 ordinal INTEGER NOT NULL UNIQUE
) STRICT;
INSERT INTO products VALUES
 ('bread','Хлеб',2000,3500,0),('milk','Молоко',4000,6500,1),('water','Вода',1500,2500,2),
 ('tea','Чай',10000,15000,3),('coffee','Кофе',18000,27000,4),('cookies','Печенье',5000,8000,5),
 ('juice','Сок',4500,7500,6),('rice','Рис',6000,9500,7),('soap','Мыло',3500,6000,8),('noodles','Лапша',2500,4500,9);
CREATE TABLE point_products (
 point_id INTEGER NOT NULL REFERENCES points(id), product_id TEXT NOT NULL REFERENCES products(id),
 retail_price INTEGER NOT NULL CHECK(retail_price>0), stock INTEGER NOT NULL CHECK(stock BETWEEN 0 AND 400),
 PRIMARY KEY(point_id,product_id)
) STRICT;
CREATE TABLE network_effects (
 operation_id INTEGER PRIMARY KEY REFERENCES operations(id), related_point_id INTEGER NOT NULL,
 transfer_id TEXT NOT NULL, capacity_before INTEGER NOT NULL, capacity_after INTEGER NOT NULL,
 rent_before INTEGER NOT NULL, rent_after INTEGER NOT NULL, stage_before INTEGER NOT NULL, stage_after INTEGER NOT NULL
) STRICT;
CREATE TRIGGER network_no_update BEFORE UPDATE ON network_effects BEGIN SELECT RAISE(ABORT,'immutable'); END;
CREATE TRIGGER network_no_delete BEFORE DELETE ON network_effects BEGIN SELECT RAISE(ABORT,'immutable'); END;
)sql");
}
}
