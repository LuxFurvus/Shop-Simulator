#include <shop/StorageSqlite.h>
#include "OperationReader.h"
#include <stdexcept>

namespace shop {
class TableSelection {
public:
    static void Validate(const TableQuery& query);
    static void BindOperations(SqliteStatement& statement, const TableQuery& query);
    static Product ProductRow(SqliteStatement& statement);
};

void TableSelection::Validate(const TableQuery& query)
{
    const auto length = query.search.size();
    const auto lastType = static_cast<int>(OperationType::NetworkDayClosed);
    if (query.page < 1 || query.page > 1000000000 || length > 800 || query.fromDay < 0 || query.toDay < 0 || query.pointId < 0 || query.type < -1 || query.type > lastType || (query.toDay != 0 && query.fromDay > query.toDay)) {
        throw std::invalid_argument("Некорректные параметры страницы или диапазона дней.");
    }
    if (query.source != "" && query.source != "manual" && query.source != "system" && query.source != "automation" && query.source != "simulation") {
        throw std::invalid_argument("Неизвестный источник операции.");
    }
}

void TableSelection::BindOperations(SqliteStatement& statement, const TableQuery& query)
{
    statement.Bind(1, query.search);
    statement.Bind(2, query.fromDay);
    statement.Bind(3, query.toDay);
    statement.Bind(4, query.type);
    statement.Bind(5, query.productId);
    statement.Bind(6, query.pointId);
    statement.Bind(7, query.source);
}

Product TableSelection::ProductRow(SqliteStatement& statement)
{
    Product product;
    product.id = statement.Text(0);
    product.name = statement.Text(1);
    product.purchasePrice = statement.Integer(2);
    product.retailPrice = statement.Integer(3);
    product.stock = statement.Integer(4);
    return product;
}

ProductPage StorageSqlite::Products(const TableQuery& query)
{
    TableSelection::Validate(query);
    if (query.availability != "all" && query.availability != "available" && query.availability != "empty") {
        throw std::invalid_argument("Неизвестный фильтр наличия товара.");
    }
    std::string sort;
    if (query.sort.empty() || query.sort == "name") sort = "shop_fold(name)";
    else if (query.sort == "stock") sort = "stock";
    else if (query.sort == "purchasePrice") sort = "purchase_price";
    else if (query.sort == "retailPrice") sort = "s.retail_price";
    else throw std::invalid_argument("Неизвестная сортировка товаров.");
    const std::string where = " WHERE s.point_id=?4 AND (?1='' OR instr(shop_fold(name || ' ' || p.id),shop_fold(?1))>0) AND (?2='all' OR (?2='available' AND stock>0) OR (?2='empty' AND stock=0)) ";
    ProductPage page;
    const auto state = LoadState();
    page.revision = state.revision;
    {
        const auto countSql = "SELECT count(*) FROM point_products s JOIN products p ON p.id=s.product_id" + where;
        const auto* text = countSql.c_str();
        SqliteStatement count(*connection_, text);
        count.Bind(1, query.search);
        count.Bind(2, query.availability);
        const auto point = query.pointId == 0 ? 1 : query.pointId;
        count.Bind(4, point);
        const bool found = count.Row();
        page.total = found ? count.Integer(0) : 0;
    }
    page.pages = page.total / 50 + (page.total % 50 == 0 ? 0 : 1);
    page.page = page.pages == 0 ? 1 : (query.page > page.pages ? page.pages : query.page);
    const auto direction = query.descending ? " DESC" : " ASC";
    const auto sql = "SELECT p.id,p.name,p.purchase_price,s.retail_price,s.stock FROM point_products s JOIN products p ON p.id=s.product_id" + where + "ORDER BY " + sort + direction + ",p.id ASC LIMIT 50 OFFSET ?3";
    const auto* text = sql.c_str();
    SqliteStatement rows(*connection_, text);
    rows.Bind(1, query.search);
    rows.Bind(2, query.availability);
    const auto point = query.pointId == 0 ? 1 : query.pointId;
    rows.Bind(4, point);
    const auto offset = (page.page - 1) * 50;
    rows.Bind(3, offset);
    while (rows.Row()) {
        const auto product = TableSelection::ProductRow(rows);
        page.items.push_back(product);
    }
    return page;
}

OperationPage StorageSqlite::Operations(const TableQuery& query)
{
    TableSelection::Validate(query);
    std::string sort;
    if (query.sort.empty() || query.sort == "order") sort = "o.id";
    else if (query.sort == "day") sort = "o.day";
    else if (query.sort == "total") sort = "o.total";
    else if (query.sort == "cashDelta") sort = "o.cash_delta";
    else if (query.sort == "walletDelta") sort = "(o.wallet_after-o.wallet_before)";
    else throw std::invalid_argument("Неизвестная сортировка операций.");
    const std::string where = R"sql( WHERE
 (?1='' OR instr(shop_fold(CAST(o.id AS TEXT) || ' ' || COALESCE(l.product_name,p.product_name,a.product_name,'') || ' ' || o.reason),shop_fold(?1))>0)
 AND (?2=0 OR o.day>=?2) AND (?3=0 OR o.day<=?3) AND (?4=-1 OR o.type=?4)
 AND (?5='' OR COALESCE(l.product_id,p.product_id,a.product_id,'')=?5)
 AND (?6=0 OR o.point_id=?6) AND (?7='' OR o.source=?7) )sql";
    const std::string joins = " FROM operations o LEFT JOIN operation_lines l ON l.operation_id=o.id LEFT JOIN price_changes p ON p.operation_id=o.id LEFT JOIN rule_changes a ON a.operation_id=o.id ";
    OperationPage page;
    const auto state = LoadState();
    page.revision = state.revision;
    {
        const auto sql = "SELECT count(*)" + joins + where;
        const auto* text = sql.c_str();
        SqliteStatement count(*connection_, text);
        TableSelection::BindOperations(count, query);
        const bool found = count.Row();
        page.total = found ? count.Integer(0) : 0;
    }
    page.pages = page.total / 50 + (page.total % 50 == 0 ? 0 : 1);
    page.page = page.pages == 0 ? 1 : (query.page > page.pages ? page.pages : query.page);
    auto sql = OperationReader::Select();
    const auto direction = query.descending ? " DESC" : " ASC";
    sql += where + "ORDER BY " + sort + direction + ",o.id" + direction + " LIMIT 50 OFFSET ?8";
    const auto* text = sql.c_str();
    SqliteStatement rows(*connection_, text);
    TableSelection::BindOperations(rows, query);
    const auto offset = (page.page - 1) * 50;
    rows.Bind(8, offset);
    while (rows.Row()) {
        const auto operation = OperationReader::Read(rows);
        page.items.push_back(operation);
    }
    return page;
}

std::optional<Operation> StorageSqlite::FindOperation(std::int64_t id)
{
    auto sql = OperationReader::Select();
    sql += "WHERE o.id=?";
    const auto* text = sql.c_str();
    SqliteStatement row(*connection_, text);
    row.Bind(1, id);
    const bool found = row.Row();
    if (!found) return std::nullopt;
    return OperationReader::Read(row);
}

std::vector<Operation> StorageSqlite::ReadOperationsAfter(std::int64_t id, int limit)
{
    auto sql = OperationReader::Select();
    sql += "WHERE o.id>? ORDER BY o.id LIMIT ?";
    const auto* text = sql.c_str();
    SqliteStatement rows(*connection_, text);
    rows.Bind(1, id);
    const auto bounded = limit > 0 && limit <= 500 ? limit : 500;
    rows.Bind(2, bounded);
    std::vector<Operation> operations;
    while (rows.Row()) {
        const auto operation = OperationReader::Read(rows);
        operations.push_back(operation);
    }
    return operations;
}
}

namespace shop {
JournalPage StorageSqlite::Journal(const TableQuery& query)
{
    TableSelection::Validate(query);
    std::string sort;
    if (query.sort.empty() || query.sort == "order") sort = "o.id";
    else if (query.sort == "day") sort = "o.day";
    else if (query.sort == "total") sort = "o.total";
    else if (query.sort == "cashDelta") sort = "o.cash_delta";
    else if (query.sort == "walletDelta") sort = "(o.wallet_after-o.wallet_before)";
    else throw std::invalid_argument("Неизвестная сортировка журнала.");
    const std::string where = R"sql( WHERE
 (?1='' OR instr(shop_fold(CAST(o.id AS TEXT) || ' ' || COALESCE(l.product_name,p.product_name,a.product_name,'') || ' ' || o.reason),shop_fold(?1))>0)
 AND (?2=0 OR o.day>=?2) AND (?3=0 OR o.day<=?3) AND (?4=-1 OR o.type=?4)
 AND (?5='' OR COALESCE(l.product_id,p.product_id,a.product_id,'')=?5)
 AND (?6=0 OR o.point_id=?6) AND (?7='' OR o.source=?7) )sql";
    const std::string joins = " FROM journal_entries o LEFT JOIN operation_lines l ON l.operation_id=o.id LEFT JOIN price_changes p ON p.operation_id=o.id LEFT JOIN rule_changes a ON a.operation_id=o.id ";
    JournalPage page;
    const auto state = LoadState();
    page.revision = state.revision;
    {
        const auto sql = "SELECT count(*)" + joins + where;
        const auto* text = sql.c_str();
        SqliteStatement count(*connection_, text);
        TableSelection::BindOperations(count, query);
        const bool found = count.Row();
        page.total = found ? count.Integer(0) : 0;
    }
    page.pages = page.total / 50 + (page.total % 50 == 0 ? 0 : 1);
    page.page = page.pages == 0 ? 1 : (query.page > page.pages ? page.pages : query.page);
    auto sql = OperationReader::JournalSelect();
    const auto direction = query.descending ? " DESC" : " ASC";
    sql += where + "ORDER BY " + sort + direction + ",o.id" + direction + " LIMIT 50 OFFSET ?8";
    const auto* text = sql.c_str();
    SqliteStatement rows(*connection_, text);
    TableSelection::BindOperations(rows, query);
    const auto offset = (page.page - 1) * 50;
    rows.Bind(8, offset);
    while (rows.Row()) {
        JournalEntry entry;
        entry.operation = OperationReader::Read(rows);
        FillJournalSources(entry, false);
        page.items.push_back(entry);
    }
    return page;
}

void StorageSqlite::FillJournalSources(JournalEntry& entry, bool details)
{
    const auto& operation = entry.operation;
    const bool grouped = operation.type == OperationType::DayClosed && !operation.commandId.empty();
    if (grouped) {
        SqliteStatement ids(*connection_, "SELECT id FROM operations WHERE command_id=?1 AND day=?2 AND point_id=?3 AND type IN (?5,?6) AND id<=?4 ORDER BY id");
        ids.Bind(1, operation.commandId);
        ids.Bind(2, operation.day);
        ids.Bind(3, operation.pointId);
        ids.Bind(4, operation.id);
        const auto rentType = static_cast<std::int64_t>(OperationType::RentAccrued);
        const auto closedType = static_cast<std::int64_t>(OperationType::DayClosed);
        ids.Bind(5, rentType);
        ids.Bind(6, closedType);
        while (ids.Row()) {
            const auto id = ids.Integer(0);
            entry.operationIds.push_back(id);
        }
    } else entry.operationIds.push_back(operation.id);
    if (!details) return;
    for (const auto id : entry.operationIds) {
        const auto source = FindOperation(id);
        if (source) entry.sourceOperations.push_back(*source);
    }
}

std::optional<JournalEntry> StorageSqlite::FindJournalEntry(std::int64_t id)
{
    auto sql = OperationReader::JournalSelect();
    sql += "WHERE o.id=?";
    const auto* text = sql.c_str();
    SqliteStatement row(*connection_, text);
    row.Bind(1, id);
    const bool found = row.Row();
    if (!found) return std::nullopt;
    JournalEntry entry;
    entry.operation = OperationReader::Read(row);
    FillJournalSources(entry, true);
    return entry;
}
}
