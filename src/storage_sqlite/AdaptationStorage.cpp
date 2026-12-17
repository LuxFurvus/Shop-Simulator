#include <shop/StorageSqlite.h>
#include <shop/StateModel.h>
#include "SqliteConnection.h"
#include <stdexcept>

namespace shop {
DemandDay StorageSqlite::ReadDemandDay(SqliteStatement& query)
{
    DemandDay result;
    result.day = query.Integer(0);
    result.pointId = query.Integer(1);
    result.productId = query.Text(2);
    result.productName = query.Text(3);
    const auto enabled = query.Integer(4);
    result.enabled = enabled != 0;
    result.algorithm = query.Text(5);
    result.manualSales = query.Integer(6);
    result.simulatedSales = query.Integer(7);
    result.sales = StateModel::Add(result.manualSales, result.simulatedSales);
    result.requests = query.Integer(8);
    result.startingStock = query.Integer(9);
    result.exhaustedOperationId = query.Integer(10);
    const auto suitable = query.Integer(11);
    result.suitable = suitable != 0;
    result.reason = query.Text(12);
    result.applied.productId = result.productId;
    result.applied.weight = query.Real(13);
    result.applied.probability = query.Real(14);
    result.applied.expectedRequests = query.Real(15);
    result.before.average = query.Real(16);
    result.before.coefficient = query.Real(17);
    result.before.suitableDays = query.Integer(18);
    result.before.lastDay = query.Integer(19);
    result.after.average = query.Real(20);
    result.after.coefficient = query.Real(21);
    result.after.suitableDays = query.Integer(22);
    result.after.lastDay = result.day;
    return result;
}

std::vector<DemandDay> StorageSqlite::ReadAdaptationDay(std::int64_t day, std::int64_t pointId)
{
    SqliteStatement query(*connection_, R"sql(SELECT day,point_id,product_id,product_name,enabled,algorithm,
 manual_sales,simulated_sales,requests,starting_stock,COALESCE(exhausted_operation_id,0),suitable,reason,
 weight,probability,expected_requests,average_before,coefficient_before,days_before,last_day_before,
 average_after,coefficient_after,days_after
 FROM demand_days WHERE day=? AND (?2=0 OR point_id=?2) ORDER BY point_id,product_id)sql");
    query.Bind(1, day);
    query.Bind(2, pointId);
    std::vector<DemandDay> results;
    while (query.Row()) {
        auto result = ReadDemandDay(query);
        results.push_back(result);
    }
    return results;
}

AdaptationSnapshot StorageSqlite::LoadAdaptation(std::int64_t pointId)
{
    AdaptationSnapshot snapshot;
    snapshot.pointId = pointId;
    SqliteStatement settings(*connection_, "SELECT enabled,revision FROM adaptation_settings WHERE id=1");
    const bool found = settings.Row();
    if (!found) throw std::runtime_error("В сохранении отсутствуют настройки адаптации.");
    const auto enabled = settings.Integer(0);
    snapshot.enabled = enabled != 0;
    snapshot.revision = settings.Integer(1);
    SqliteStatement query(*connection_, R"sql(SELECT d.point_id,d.product_id,p.name,d.average,d.coefficient,d.suitable_days,d.last_day
 FROM demand_parameters d JOIN products p ON p.id=d.product_id WHERE d.point_id=? ORDER BY p.ordinal)sql");
    query.Bind(1, pointId);
    while (query.Row()) {
        DemandItem item;
        item.pointId = query.Integer(0);
        item.productId = query.Text(1);
        item.productName = query.Text(2);
        item.parameters.average = query.Real(3);
        item.parameters.coefficient = query.Real(4);
        item.parameters.suitableDays = query.Integer(5);
        item.parameters.lastDay = query.Integer(6);
        snapshot.items.push_back(item);
    }
    const bool empty = snapshot.items.empty();
    if (empty) throw std::invalid_argument("Торговая точка не найдена.");
    SqliteStatement latest(*connection_, "SELECT COALESCE(MAX(day),0) FROM demand_days WHERE point_id=?");
    latest.Bind(1, pointId);
    const bool hasLatest = latest.Row();
    const auto latestDay = hasLatest ? latest.Integer(0) : 0;
    const auto results = ReadAdaptationDay(latestDay, pointId);
    for (auto& item : snapshot.items) {
        for (const auto& result : results) {
            if (result.productId == item.productId) item.latest = result;
        }
    }
    return snapshot;
}

std::vector<DemandDay> StorageSqlite::DaySales(std::int64_t day, std::int64_t pointId)
{
    SqliteStatement query(*connection_, R"sql(SELECT p.id,p.name,
 COALESCE(SUM(CASE WHEN o.type=?3 AND o.source='manual' THEN l.quantity ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN o.type=?3 AND o.source='simulation' THEN l.quantity ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN o.type IN (?3,?4) AND o.source='simulation' THEN 1 ELSE 0 END),0),
 COALESCE(MIN(CASE WHEN o.type=?3 AND o.source='simulation' AND l.stock_after=0 THEN o.id END),0)
 FROM point_products s JOIN products p ON p.id=s.product_id
 LEFT JOIN operation_lines l ON l.product_id=p.id AND l.operation_id IN (SELECT id FROM operations WHERE day=?1 AND point_id=?2)
 LEFT JOIN operations o ON o.id=l.operation_id
 WHERE s.point_id=?2 GROUP BY p.id,p.name,p.ordinal ORDER BY p.ordinal)sql");
    query.Bind(1, day);
    query.Bind(2, pointId);
    const auto saleType = static_cast<std::int64_t>(OperationType::Sale);
    const auto unfulfilledType = static_cast<std::int64_t>(OperationType::Unfulfilled);
    query.Bind(3, saleType);
    query.Bind(4, unfulfilledType);
    std::vector<DemandDay> results;
    while (query.Row()) {
        DemandDay result;
        result.day = day;
        result.pointId = pointId;
        result.productId = query.Text(0);
        result.productName = query.Text(1);
        result.manualSales = query.Integer(2);
        result.simulatedSales = query.Integer(3);
        result.requests = query.Integer(4);
        result.exhaustedOperationId = query.Integer(5);
        results.push_back(result);
    }
    return results;
}

void StorageSqlite::SaveAdaptationDay(const DemandDay& result)
{
    SqliteStatement row(*connection_, "INSERT INTO demand_days VALUES(?,?,?,?,?,?,?,?,?,?,NULLIF(?,0),?,?,?,?,?,?,?,?,?,?,?,?)");
    row.Bind(1, result.day);
    row.Bind(2, result.pointId);
    row.Bind(3, result.productId);
    row.Bind(4, result.productName);
    const std::int64_t enabled = result.enabled ? 1 : 0;
    row.Bind(5, enabled);
    row.Bind(6, result.algorithm);
    row.Bind(7, result.manualSales);
    row.Bind(8, result.simulatedSales);
    row.Bind(9, result.requests);
    row.Bind(10, result.startingStock);
    row.Bind(11, result.exhaustedOperationId);
    const std::int64_t suitable = result.suitable ? 1 : 0;
    row.Bind(12, suitable);
    row.Bind(13, result.reason);
    row.BindReal(14, result.applied.weight);
    row.BindReal(15, result.applied.probability);
    row.BindReal(16, result.applied.expectedRequests);
    row.BindReal(17, result.before.average);
    row.BindReal(18, result.before.coefficient);
    row.Bind(19, result.before.suitableDays);
    row.Bind(20, result.before.lastDay);
    row.BindReal(21, result.after.average);
    row.BindReal(22, result.after.coefficient);
    row.Bind(23, result.after.suitableDays);
    row.Done();
    SqliteStatement update(*connection_, "UPDATE demand_parameters SET average=?,coefficient=?,suitable_days=?,last_day=? WHERE point_id=? AND product_id=? AND last_day=?");
    update.BindReal(1, result.after.average);
    update.BindReal(2, result.after.coefficient);
    update.Bind(3, result.after.suitableDays);
    update.Bind(4, result.day);
    update.Bind(5, result.pointId);
    update.Bind(6, result.productId);
    update.Bind(7, result.before.lastDay);
    update.Done();
    connection_->Execute("UPDATE adaptation_settings SET revision=revision+1 WHERE id=1");
}

void StorageSqlite::ChangeAdaptation(const AdaptationCommand& command, std::int64_t day)
{
    SqliteStatement event(*connection_, "INSERT INTO adaptation_events SELECT ?,?,?,enabled,CASE WHEN ?=1 THEN enabled ELSE ? END FROM adaptation_settings WHERE id=1");
    event.Bind(1, command.id);
    event.Bind(2, day);
    const std::int64_t reset = command.reset ? 1 : 0;
    const std::int64_t enabled = command.enabled ? 1 : 0;
    event.Bind(3, reset);
    event.Bind(4, reset);
    event.Bind(5, enabled);
    event.Done();
    if (command.reset) {
        connection_->Execute("UPDATE demand_parameters SET average=10.0,coefficient=1.0,suitable_days=0");
    } else {
        SqliteStatement update(*connection_, "UPDATE adaptation_settings SET enabled=? WHERE id=1");
        update.Bind(1, enabled);
        update.Done();
    }
    connection_->Execute("UPDATE adaptation_settings SET revision=revision+1 WHERE id=1");
}
}
