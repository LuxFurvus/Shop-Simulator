#include <shop/StorageSqlite.h>
#include "SqliteConnection.h"
#include "OperationReader.h"
#include <limits>
#include <stdexcept>
#include <shop/StateModel.h>

namespace shop {
class SummaryArithmetic {
public:
    static std::int64_t Subtract(std::int64_t left, std::int64_t right);
};

std::int64_t SummaryArithmetic::Subtract(std::int64_t left, std::int64_t right)
{
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    if (right < 0 || left < minimum + right) throw std::overflow_error("Переполнение денежного результата дня.");
    return left - right;
}

RandomState StorageSqlite::LoadRandom()
{
    SqliteStatement query(*connection_, "SELECT engine FROM random_state WHERE id=1");
    const bool found = query.Row();
    if (!found) throw std::runtime_error("В сохранении отсутствует генератор покупателей.");
    RandomState state;
    state.engine = query.Text(0);
    return state;
}

void StorageSqlite::SaveRandom(const RandomState& random)
{
    SqliteStatement update(*connection_, "UPDATE random_state SET engine=? WHERE id=1");
    update.Bind(1, random.engine);
    update.Done();
}

SimulationJob StorageSqlite::ReadJob(SqliteStatement& statement)
{
    SimulationJob job;
    job.id = statement.Text(0);
    job.startDay = statement.Integer(1);
    job.requestedDays = statement.Integer(2);
    job.completedDays = statement.Integer(3);
    const auto status = statement.Integer(4);
    job.status = static_cast<JobStatus>(status);
    job.error = statement.Text(5);
    return job;
}

std::optional<SimulationJob> StorageSqlite::FindJob(const std::string& id)
{
    SqliteStatement query(*connection_, "SELECT id,start_day,requested_days,completed_days,status,error FROM simulation_jobs WHERE id=?");
    query.Bind(1, id);
    const bool found = query.Row();
    if (!found) return std::nullopt;
    return ReadJob(query);
}

std::optional<SimulationJob> StorageSqlite::LatestJob()
{
    SqliteStatement query(*connection_, "SELECT id,start_day,requested_days,completed_days,status,error FROM simulation_jobs ORDER BY rowid DESC LIMIT 1");
    const bool found = query.Row();
    if (!found) return std::nullopt;
    return ReadJob(query);
}

void StorageSqlite::SaveJob(const SimulationJob& job)
{
    SqliteStatement statement(*connection_, "INSERT INTO simulation_jobs VALUES(?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET completed_days=excluded.completed_days,status=excluded.status,error=excluded.error");
    statement.Bind(1, job.id);
    statement.Bind(2, job.startDay);
    statement.Bind(3, job.requestedDays);
    statement.Bind(4, job.completedDays);
    const auto status = static_cast<std::int64_t>(job.status);
    statement.Bind(5, status);
    statement.Bind(6, job.error);
    statement.Done();
}

void StorageSqlite::InterruptJobs()
{
    connection_->Execute("UPDATE simulation_jobs SET status=5,error='Программа закрылась до завершения пакета. Завершённые дни сохранены; пакет остановлен.' WHERE status IN (0,1,2)");
}

DaySummary StorageSqlite::SummarizeDay(std::int64_t day, std::int64_t pointId)
{
    DaySummary summary;
    summary.day = day;
    auto state = LoadState();
    StateModel::Select(state, pointId);
    summary.pointId = state.pointId;
    summary.cash = state.cash;
    summary.wallet = state.wallet;
    summary.products = state.products;
    SqliteStatement totals(*connection_, R"sql(SELECT
 COALESCE(SUM(CASE WHEN source='simulation' AND type IN (?3,?4) THEN 1 ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN source='simulation' AND type=?3 THEN 1 ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN source='simulation' AND type=?4 THEN 1 ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type=?3 THEN total ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type=?5 THEN total ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type=?6 THEN total ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type IN (?7,?8) THEN total ELSE 0 END),0)
 FROM operations WHERE day=?1 AND point_id=?2)sql");
    totals.Bind(1, day);
    totals.Bind(2, pointId);
    const auto saleType = static_cast<std::int64_t>(OperationType::Sale);
    const auto unfulfilledType = static_cast<std::int64_t>(OperationType::Unfulfilled);
    const auto supplyType = static_cast<std::int64_t>(OperationType::Supply);
    const auto rentType = static_cast<std::int64_t>(OperationType::RentAccrued);
    const auto upgradedType = static_cast<std::int64_t>(OperationType::PointUpgraded);
    const auto expansionType = static_cast<std::int64_t>(OperationType::ExpansionExpense);
    totals.Bind(3, saleType);
    totals.Bind(4, unfulfilledType);
    totals.Bind(5, supplyType);
    totals.Bind(6, rentType);
    totals.Bind(7, upgradedType);
    totals.Bind(8, expansionType);
    const bool found = totals.Row();
    if (!found) throw std::runtime_error("Не удалось получить итог дня.");
    summary.requests = totals.Integer(0);
    summary.purchasesCount = totals.Integer(1);
    summary.unfulfilled = totals.Integer(2);
    summary.revenue = totals.Integer(3);
    summary.purchases = totals.Integer(4);
    summary.rent = totals.Integer(5);
    summary.expansion = totals.Integer(6);
    const auto beforeRent = SummaryArithmetic::Subtract(summary.revenue, summary.purchases);
    const auto afterRent = SummaryArithmetic::Subtract(beforeRent, summary.rent);
    summary.result = SummaryArithmetic::Subtract(afterRent, summary.expansion);
    return summary;
}

void StorageSqlite::SaveDaySummary(const DaySummary& summary)
{
    SqliteStatement insert(*connection_, "INSERT INTO day_summaries VALUES(?,?,?,?,?,?,?,?,?,?,?,?)");
    insert.Bind(1, summary.day);
    insert.Bind(2, summary.pointId);
    insert.Bind(3, summary.requests);
    insert.Bind(4, summary.purchasesCount);
    insert.Bind(5, summary.unfulfilled);
    insert.Bind(6, summary.revenue);
    insert.Bind(7, summary.purchases);
    insert.Bind(8, summary.rent);
    insert.Bind(9, summary.result);
    insert.Bind(10, summary.cash);
    insert.Bind(11, summary.wallet);
    insert.Bind(12, summary.expansion);
    insert.Done();
    for (const auto& product : summary.products) {
        SqliteStatement line(*connection_, "INSERT INTO day_summary_products VALUES(?,?,?,?,?,?,?)");
        line.Bind(1, summary.day);
        line.Bind(2, product.id);
        line.Bind(3, product.name);
        line.Bind(4, product.purchasePrice);
        line.Bind(5, product.retailPrice);
        line.Bind(6, product.stock);
        line.Bind(7, summary.pointId);
        line.Done();
    }
}

void StorageSqlite::LoadSummaryProducts(DaySummary& summary)
{
    SqliteStatement query(*connection_, "SELECT product_id,name,purchase_price,retail_price,stock FROM day_summary_products WHERE day=? AND point_id=? ORDER BY product_id");
    query.Bind(1, summary.day);
    query.Bind(2, summary.pointId);
    while (query.Row()) {
        Product product;
        product.id = query.Text(0);
        product.name = query.Text(1);
        product.purchasePrice = query.Integer(2);
        product.retailPrice = query.Integer(3);
        product.stock = query.Integer(4);
        summary.products.push_back(product);
    }
}

std::optional<DaySummary> StorageSqlite::FindDaySummary(std::int64_t day, std::int64_t pointId)
{
    SqliteStatement query(*connection_, "SELECT day,point_id,requests,purchases_count,unfulfilled,revenue,purchases,rent,result,cash,wallet,expansion FROM day_summaries WHERE day=? AND (?2=0 OR point_id=?2) ORDER BY point_id");
    query.Bind(1, day);
    query.Bind(2, pointId);
    DaySummary summary;
    summary.day = day;
    summary.pointId = pointId;
    bool found = false;
    while (query.Row()) {
        found = true;
        const auto requests = query.Integer(2);
        summary.requests = StateModel::Add(summary.requests, requests);
        const auto purchasesCount = query.Integer(3);
        summary.purchasesCount = StateModel::Add(summary.purchasesCount, purchasesCount);
        const auto unfulfilled = query.Integer(4);
        summary.unfulfilled = StateModel::Add(summary.unfulfilled, unfulfilled);
        const auto revenue = query.Integer(5);
        summary.revenue = StateModel::Add(summary.revenue, revenue);
        const auto purchases = query.Integer(6);
        summary.purchases = StateModel::Add(summary.purchases, purchases);
        const auto rent = query.Integer(7);
        summary.rent = StateModel::Add(summary.rent, rent);
        const auto result = query.Integer(8);
        summary.result = StateModel::Add(summary.result, result);
        const auto cash = query.Integer(9);
        summary.cash = StateModel::Add(summary.cash, cash);
        summary.wallet = query.Integer(10);
        const auto expansion = query.Integer(11);
        summary.expansion = StateModel::Add(summary.expansion, expansion);
        DaySummary point;
        point.day = day;
        point.pointId = query.Integer(1);
        LoadSummaryProducts(point);
        for (auto product : point.products) {
            if (pointId == 0) {
                const auto number = std::to_string(point.pointId);
                product.id = number + "/" + product.id;
                product.name = "Точка № " + number + " · " + product.name;
            }
            summary.products.push_back(product);
        }
    }
    if (!found) return std::nullopt;
    auto sql = OperationReader::Select();
    sql += " WHERE o.day=? AND o.source='automation' AND (?2=0 OR o.point_id=?2) ORDER BY o.id";
    const auto* text = sql.c_str();
    SqliteStatement attempts(*connection_, text);
    attempts.Bind(1, day);
    attempts.Bind(2, pointId);
    while (attempts.Row()) {
        const auto operation = OperationReader::Read(attempts);
        summary.automation.push_back(operation);
    }
    return summary;
}

std::vector<Operation> StorageSqlite::LastAutomationAttempts(std::int64_t pointId)
{
    auto sql = OperationReader::Select();
    sql += " WHERE o.id IN (SELECT MAX(a.id) FROM operations a JOIN operation_lines b ON b.operation_id=a.id WHERE a.point_id=? AND a.source='automation' GROUP BY b.product_id) ORDER BY o.id";
    const auto* text = sql.c_str();
    SqliteStatement query(*connection_, text);
    query.Bind(1, pointId);
    std::vector<Operation> operations;
    while (query.Row()) {
        const auto operation = OperationReader::Read(query);
        operations.push_back(operation);
    }
    return operations;
}
}
