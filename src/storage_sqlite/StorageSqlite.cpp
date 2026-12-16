#include <shop/StorageSqlite.h>
#include "Schema.h"
#include <stdexcept>

namespace shop {
StorageSqlite::StorageSqlite(const std::filesystem::path& path, const GameState& initial, const Operation& opening)
{
    const bool existed = std::filesystem::exists(path);
    try {
        connection_ = std::make_unique<SqliteConnection>(path);
        const bool created = Schema::Prepare(*connection_, existed);
        if (created) {
            Initialize(initial, opening);
        }
        const auto state = LoadState();
        const auto recent = RecentOperations(1);
        const bool noHistory = recent.empty();
        if (noHistory || state.revision < 1) {
            throw std::runtime_error("В сохранении отсутствует игровая история. Новая игра не создана.");
        }
        Begin();
        connection_->Execute("UPDATE shop SET cash=cash WHERE id=1");
        Commit();
    } catch (...) {
        if (connection_) {
            Rollback();
            connection_.reset();
        }
        if (!existed) {
            // Only remove the new file created by this failed initialization, never an existing save.
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
        throw;
    }
}

StorageSqlite::~StorageSqlite() = default;

void StorageSqlite::Initialize(const GameState& initial, const Operation& opening)
{
    Begin();
    try {
        Schema::Create(*connection_);
        {
            SqliteStatement point(*connection_, "INSERT INTO shop VALUES(?,?,?,?,?,?,?,?)");
            point.Bind(1, initial.pointId);
            point.Bind(2, initial.cash);
            point.Bind(3, initial.debt);
            point.Bind(4, initial.capacity);
            point.Bind(5, initial.day);
            point.Bind(6, initial.completedDays);
            point.Bind(7, initial.revenue);
            point.Bind(8, initial.revision);
            point.Done();
        }
        for (const auto& product : initial.products) {
            SqliteStatement insert(*connection_, "INSERT INTO products VALUES(?,?,?,?,?)");
            insert.Bind(1, product.id);
            insert.Bind(2, product.name);
            insert.Bind(3, product.purchasePrice);
            insert.Bind(4, product.retailPrice);
            insert.Bind(5, product.stock);
            insert.Done();
        }
        SaveState(initial);
        Append(opening);
        Commit();
    } catch (...) {
        Rollback();
        throw;
    }
}

void StorageSqlite::Begin()
{
    connection_->Execute("BEGIN IMMEDIATE");
}

void StorageSqlite::Commit()
{
    connection_->Execute("COMMIT");
}

void StorageSqlite::Rollback() noexcept
{
    connection_->Rollback();
}

GameState StorageSqlite::LoadState()
{
    GameState state;
    SqliteStatement query(*connection_, "SELECT id,cash,debt,capacity,day,completed_days,revenue,revision FROM shop WHERE id=1");
    const bool found = query.Row();
    if (!found) {
        throw std::runtime_error("Сохранение не содержит состояния ларька.");
    }
    state.pointId = query.Integer(0);
    state.cash = query.Integer(1);
    state.debt = query.Integer(2);
    state.capacity = query.Integer(3);
    state.day = query.Integer(4);
    state.completedDays = query.Integer(5);
    state.revenue = query.Integer(6);
    state.revision = query.Integer(7);
    SqliteStatement products(*connection_, "SELECT id,name,purchase_price,retail_price,stock FROM products ORDER BY CASE id WHEN 'bread' THEN 0 WHEN 'milk' THEN 1 ELSE 2 END");
    std::int64_t used = 0;
    while (products.Row()) {
        Product product;
        product.id = products.Text(0);
        product.name = products.Text(1);
        product.purchasePrice = products.Integer(2);
        product.retailPrice = products.Integer(3);
        product.stock = products.Integer(4);
        if (product.stock < 0 || product.stock > state.capacity || product.purchasePrice <= 0 || product.retailPrice <= 0) {
            throw std::runtime_error("В сохранении некорректные товары или остатки.");
        }
        used += product.stock;
        state.products.push_back(product);
    }
    const auto count = state.products.size();
    if (count != 3 || used > state.capacity || state.capacity != 100 || state.cash < 0 || state.revenue < 0 || state.debt != 0 || state.day != 1 || state.completedDays != 0 || state.revision < 1) {
        throw std::runtime_error("Игровые данные сохранения повреждены или несовместимы.");
    }
    if (state.products[0].id != "bread" || state.products[1].id != "milk" || state.products[2].id != "water") {
        throw std::runtime_error("Ассортимент сохранения несовместим с этой версией.");
    }
    return state;
}

void StorageSqlite::SaveState(const GameState& state)
{
    SqliteStatement update(*connection_, "UPDATE shop SET cash=?,debt=?,capacity=?,day=?,completed_days=?,revenue=?,revision=? WHERE id=1");
    update.Bind(1, state.cash);
    update.Bind(2, state.debt);
    update.Bind(3, state.capacity);
    update.Bind(4, state.day);
    update.Bind(5, state.completedDays);
    update.Bind(6, state.revenue);
    update.Bind(7, state.revision);
    update.Done();
    for (const auto& product : state.products) {
        SqliteStatement stock(*connection_, "UPDATE products SET stock=? WHERE id=?");
        stock.Bind(1, product.stock);
        stock.Bind(2, product.id);
        stock.Done();
    }
}

std::int64_t StorageSqlite::Append(const Operation& operation)
{
    SqliteStatement insert(*connection_, "INSERT INTO operations(day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason) VALUES(?,?,?,?,?,?,?,?,?,?)");
    insert.Bind(1, operation.day);
    insert.Bind(2, operation.pointId);
    const auto type = static_cast<std::int64_t>(operation.type);
    insert.Bind(3, type);
    insert.Bind(4, operation.source);
    insert.Bind(5, operation.total);
    insert.Bind(6, operation.cashBefore);
    insert.Bind(7, operation.cashAfter);
    insert.Bind(8, operation.debtBefore);
    insert.Bind(9, operation.debtAfter);
    insert.Bind(10, operation.reason);
    insert.Done();
    auto* handle = connection_->Handle();
    const auto id = sqlite3_last_insert_rowid(handle);
    const bool hasProduct = !operation.productId.empty();
    if (hasProduct) {
        SqliteStatement line(*connection_, "INSERT INTO operation_lines(operation_id,product_id,product_name,quantity,price,stock_before,stock_after) VALUES(?,?,?,?,?,?,?)");
        line.Bind(1, id);
        line.Bind(2, operation.productId);
        line.Bind(3, operation.productName);
        line.Bind(4, operation.quantity);
        line.Bind(5, operation.price);
        line.Bind(6, operation.stockBefore);
        line.Bind(7, operation.stockAfter);
        line.Done();
    }
    return id;
}

std::vector<Operation> StorageSqlite::RecentOperations(int limit)
{
    SqliteStatement query(*connection_, R"sql(SELECT o.id,o.day,o.point_id,o.type,o.source,o.total,
o.cash_before,o.cash_after,o.debt_before,o.debt_after,o.reason,
COALESCE(l.product_id,''),COALESCE(l.product_name,''),COALESCE(l.quantity,0),
COALESCE(l.price,0),COALESCE(l.stock_before,0),COALESCE(l.stock_after,0)
FROM operations o LEFT JOIN operation_lines l ON l.operation_id=o.id ORDER BY o.id DESC LIMIT ?)sql");
    const auto bounded = limit > 0 && limit <= 20 ? limit : 20;
    query.Bind(1, bounded);
    std::vector<Operation> operations;
    while (query.Row()) {
        Operation operation;
        operation.id = query.Integer(0);
        operation.day = query.Integer(1);
        operation.pointId = query.Integer(2);
        const auto type = query.Integer(3);
        operation.type = static_cast<OperationType>(type);
        operation.source = query.Text(4);
        operation.total = query.Integer(5);
        operation.cashBefore = query.Integer(6);
        operation.cashAfter = query.Integer(7);
        operation.debtBefore = query.Integer(8);
        operation.debtAfter = query.Integer(9);
        operation.reason = query.Text(10);
        operation.productId = query.Text(11);
        operation.productName = query.Text(12);
        operation.quantity = query.Integer(13);
        operation.price = query.Integer(14);
        operation.stockBefore = query.Integer(15);
        operation.stockAfter = query.Integer(16);
        operations.push_back(operation);
    }
    return operations;
}

std::optional<StoredCommand> StorageSqlite::FindCommand(const std::string& id)
{
    SqliteStatement query(*connection_, "SELECT type,product_id,quantity,accepted,code,message,COALESCE(operation_id,0) FROM commands WHERE id=?");
    query.Bind(1, id);
    const bool found = query.Row();
    if (!found) {
        return std::nullopt;
    }
    StoredCommand stored;
    stored.command.id = id;
    const auto type = query.Integer(0);
    stored.command.type = static_cast<CommandType>(type);
    stored.command.productId = query.Text(1);
    stored.command.quantity = query.Integer(2);
    const auto accepted = query.Integer(3);
    stored.result.accepted = accepted != 0;
    stored.result.code = query.Text(4);
    stored.result.message = query.Text(5);
    stored.result.operationId = query.Integer(6);
    return stored;
}

void StorageSqlite::SaveCommand(const StoredCommand& stored)
{
    SqliteStatement insert(*connection_, "INSERT INTO commands VALUES(?,?,?,?,?,?,?,NULLIF(?,0))");
    insert.Bind(1, stored.command.id);
    const auto type = static_cast<std::int64_t>(stored.command.type);
    insert.Bind(2, type);
    insert.Bind(3, stored.command.productId);
    insert.Bind(4, stored.command.quantity);
    const std::int64_t accepted = stored.result.accepted ? 1 : 0;
    insert.Bind(5, accepted);
    insert.Bind(6, stored.result.code);
    insert.Bind(7, stored.result.message);
    insert.Bind(8, stored.result.operationId);
    insert.Done();
}
}
