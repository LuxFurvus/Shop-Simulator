#include <shop/StorageSqlite.h>
#include "SqliteConnection.h"
#include "OperationReader.h"
#include <limits>
#include <stdexcept>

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
    SqliteStatement query(*connection_, "SELECT algorithm,engine FROM random_state WHERE id=1");
    const bool found = query.Row();
    if (!found) throw std::runtime_error("В сохранении отсутствует генератор покупателей.");
    RandomState state;
    state.algorithm = query.Text(0);
    state.engine = query.Text(1);
    return state;
}

void StorageSqlite::SaveRandom(const RandomState& random)
{
    SqliteStatement update(*connection_, "UPDATE random_state SET algorithm=?,engine=? WHERE id=1");
    update.Bind(1, random.algorithm);
    update.Bind(2, random.engine);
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

DaySummary StorageSqlite::SummarizeDay(std::int64_t day)
{
    DaySummary summary;
    summary.day = day;
    const auto state = LoadState();
    summary.pointId = state.pointId;
    summary.cash = state.cash;
    summary.wallet = state.wallet;
    summary.products = state.products;
    SqliteStatement totals(*connection_, R"sql(SELECT
 COALESCE(SUM(CASE WHEN source='simulation' AND type IN (2,3) THEN 1 ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN source='simulation' AND type=2 THEN 1 ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN source='simulation' AND type=3 THEN 1 ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type=2 THEN total ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type=1 THEN total ELSE 0 END),0),
 COALESCE(SUM(CASE WHEN type=6 THEN total ELSE 0 END),0)
 FROM operations WHERE day=?)sql");
    totals.Bind(1, day);
    const bool found = totals.Row();
    if (!found) throw std::runtime_error("Не удалось получить итог дня.");
    summary.requests = totals.Integer(0);
    summary.purchasesCount = totals.Integer(1);
    summary.unfulfilled = totals.Integer(2);
    summary.revenue = totals.Integer(3);
    summary.purchases = totals.Integer(4);
    summary.rent = totals.Integer(5);
    const auto beforeRent = SummaryArithmetic::Subtract(summary.revenue, summary.purchases);
    summary.result = SummaryArithmetic::Subtract(beforeRent, summary.rent);
    return summary;
}

void StorageSqlite::SaveDaySummary(const DaySummary& summary)
{
    SqliteStatement insert(*connection_, "INSERT INTO day_summaries VALUES(?,?,?,?,?,?,?,?,?,?,?)");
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
    insert.Done();
    for (const auto& product : summary.products) {
        SqliteStatement line(*connection_, "INSERT INTO day_summary_products VALUES(?,?,?,?,?,?)");
        line.Bind(1, summary.day);
        line.Bind(2, product.id);
        line.Bind(3, product.name);
        line.Bind(4, product.purchasePrice);
        line.Bind(5, product.retailPrice);
        line.Bind(6, product.stock);
        line.Done();
    }
}

void StorageSqlite::LoadSummaryProducts(DaySummary& summary)
{
    SqliteStatement query(*connection_, "SELECT product_id,name,purchase_price,retail_price,stock FROM day_summary_products WHERE day=? ORDER BY CASE product_id WHEN 'bread' THEN 0 WHEN 'milk' THEN 1 ELSE 2 END");
    query.Bind(1, summary.day);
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

std::optional<DaySummary> StorageSqlite::FindDaySummary(std::int64_t day)
{
    SqliteStatement query(*connection_, "SELECT day,point_id,requests,purchases_count,unfulfilled,revenue,purchases,rent,result,cash,wallet FROM day_summaries WHERE day=?");
    query.Bind(1, day);
    const bool found = query.Row();
    if (!found) return std::nullopt;
    DaySummary summary;
    summary.day = query.Integer(0);
    summary.pointId = query.Integer(1);
    summary.requests = query.Integer(2);
    summary.purchasesCount = query.Integer(3);
    summary.unfulfilled = query.Integer(4);
    summary.revenue = query.Integer(5);
    summary.purchases = query.Integer(6);
    summary.rent = query.Integer(7);
    summary.result = query.Integer(8);
    summary.cash = query.Integer(9);
    summary.wallet = query.Integer(10);
    LoadSummaryProducts(summary);
    auto sql = OperationReader::Select();
    sql += " WHERE o.day=? AND o.source='automation' ORDER BY o.id";
    const auto* text = sql.c_str();
    SqliteStatement attempts(*connection_, text);
    attempts.Bind(1, day);
    while (attempts.Row()) {
        const auto operation = OperationReader::Read(attempts);
        summary.automation.push_back(operation);
    }
    return summary;
}

std::vector<Operation> StorageSqlite::LastAutomationAttempts()
{
    auto sql = OperationReader::Select();
    sql += " WHERE o.id IN (SELECT MAX(a.id) FROM operations a JOIN operation_lines b ON b.operation_id=a.id WHERE a.point_id=1 AND a.source='automation' GROUP BY b.product_id) ORDER BY o.id";
    const auto* text = sql.c_str();
    SqliteStatement query(*connection_, text);
    std::vector<Operation> operations;
    while (query.Row()) {
        const auto operation = OperationReader::Read(query);
        operations.push_back(operation);
    }
    return operations;
}
}
