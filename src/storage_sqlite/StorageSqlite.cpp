#include <shop/StorageSqlite.h>
#include "Schema.h"
#include "OperationReader.h"
#include <stdexcept>

namespace shop {
StorageSqlite::StorageSqlite(const std::filesystem::path& path, const GameState& initial, const Operation& opening)
{
    const bool existed = std::filesystem::exists(path);
    try {
        connection_ = std::make_unique<SqliteConnection>(path);
        const bool created = Schema::Prepare(*connection_, existed, path);
        if (created) Initialize(initial, opening);
        const auto state = LoadState();
        const auto recent = RecentOperations(1);
        const bool empty = recent.empty();
        if (empty || state.revision < 1) throw std::runtime_error("В сохранении отсутствует игровая история. Новая игра не создана.");
        Begin();
        connection_->Execute("UPDATE shop SET cash=cash WHERE id=1");
        Commit();
    } catch (...) {
        if (connection_) { Rollback(); connection_.reset(); }
        if (!existed) {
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
            SqliteStatement point(*connection_, "INSERT INTO shop VALUES(?,?,?,?,?,?,?,?,?)");
            point.Bind(1, initial.pointId);
            point.Bind(2, initial.cash);
            point.Bind(3, initial.debt);
            point.Bind(4, initial.capacity);
            point.Bind(5, initial.day);
            point.Bind(6, initial.completedDays);
            point.Bind(7, initial.revenue);
            point.Bind(8, initial.revision);
            point.Bind(9, initial.wallet);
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
        Append(opening);
        connection_->Execute("PRAGMA user_version=2");
        Commit();
    } catch (...) { Rollback(); throw; }
}

void StorageSqlite::Begin() { connection_->Execute("BEGIN IMMEDIATE"); }
void StorageSqlite::BeginRead() { connection_->Execute("BEGIN"); }
void StorageSqlite::Commit() { connection_->Execute("COMMIT"); }
void StorageSqlite::Rollback() noexcept { connection_->Rollback(); }

GameState StorageSqlite::LoadState()
{
    GameState state;
    SqliteStatement query(*connection_, "SELECT id,cash,debt,capacity,day,completed_days,revenue,revision,wallet FROM shop WHERE id=1");
    const bool found = query.Row();
    if (!found) throw std::runtime_error("Сохранение не содержит состояния ларька.");
    state.pointId = query.Integer(0);
    state.cash = query.Integer(1);
    state.debt = query.Integer(2);
    state.capacity = query.Integer(3);
    state.day = query.Integer(4);
    state.completedDays = query.Integer(5);
    state.revenue = query.Integer(6);
    state.revision = query.Integer(7);
    state.wallet = query.Integer(8);
    SqliteStatement products(*connection_, "SELECT id,name,purchase_price,retail_price,stock FROM products ORDER BY CASE id WHEN 'bread' THEN 0 WHEN 'milk' THEN 1 ELSE 2 END");
    std::int64_t used = 0;
    while (products.Row()) {
        Product product;
        product.id = products.Text(0);
        product.name = products.Text(1);
        product.purchasePrice = products.Integer(2);
        product.retailPrice = products.Integer(3);
        product.stock = products.Integer(4);
        if (product.stock < 0 || product.stock > state.capacity || product.purchasePrice <= 0 || product.retailPrice < product.purchasePrice) {
            throw std::runtime_error("В сохранении некорректные товары или цены.");
        }
        used += product.stock;
        state.products.push_back(product);
    }
    const auto count = state.products.size();
    if (count != 3 || used > state.capacity || state.capacity != 100 || state.cash < 0 || state.revenue < 0 || state.debt < 0 || state.wallet < 0 || state.day < 1 || state.completedDays != state.day - 1 || state.revision < 1) {
        throw std::runtime_error("Игровые данные сохранения повреждены или несовместимы.");
    }
    if (state.products[0].id != "bread" || state.products[1].id != "milk" || state.products[2].id != "water") {
        throw std::runtime_error("Ассортимент сохранения несовместим с этой версией.");
    }
    return state;
}

void StorageSqlite::SaveState(const GameState& state)
{
    SqliteStatement update(*connection_, "UPDATE shop SET cash=?,debt=?,capacity=?,day=?,completed_days=?,revenue=?,revision=?,wallet=? WHERE id=1");
    update.Bind(1, state.cash);
    update.Bind(2, state.debt);
    update.Bind(3, state.capacity);
    update.Bind(4, state.day);
    update.Bind(5, state.completedDays);
    update.Bind(6, state.revenue);
    update.Bind(7, state.revision);
    update.Bind(8, state.wallet);
    update.Done();
    for (const auto& product : state.products) {
        SqliteStatement item(*connection_, "UPDATE products SET stock=?,retail_price=? WHERE id=?");
        item.Bind(1, product.stock);
        item.Bind(2, product.retailPrice);
        item.Bind(3, product.id);
        item.Done();
    }
}

std::int64_t StorageSqlite::Append(const Operation& operation)
{
    SqliteStatement insert(*connection_, "INSERT INTO operations(day,point_id,type,source,total,cash_before,cash_after,debt_before,debt_after,reason,wallet_before,wallet_after,command_id) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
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
    insert.Bind(11, operation.walletBefore);
    insert.Bind(12, operation.walletAfter);
    insert.Bind(13, operation.commandId);
    insert.Done();
    auto* handle = connection_->Handle();
    const auto id = sqlite3_last_insert_rowid(handle);
    if (operation.type == OperationType::PriceChange) {
        SqliteStatement price(*connection_, "INSERT INTO price_changes VALUES(?,?,?,?,?)");
        price.Bind(1, id);
        price.Bind(2, operation.productId);
        price.Bind(3, operation.productName);
        price.Bind(4, operation.priceBefore);
        price.Bind(5, operation.priceAfter);
        price.Done();
    } else {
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
    }
    return id;
}

std::vector<Operation> StorageSqlite::RecentOperations(int limit)
{
    auto sql = OperationReader::Select();
    sql += "ORDER BY o.id DESC LIMIT ?";
    const auto* text = sql.c_str();
    SqliteStatement query(*connection_, text);
    const auto bounded = limit > 0 && limit <= 20 ? limit : 20;
    query.Bind(1, bounded);
    std::vector<Operation> result;
    while (query.Row()) {
        const auto item = OperationReader::Read(query);
        result.push_back(item);
    }
    return result;
}

std::optional<StoredCommand> StorageSqlite::FindCommand(const std::string& id)
{
    SqliteStatement query(*connection_, "SELECT type,product_id,quantity,accepted,code,message,COALESCE(operation_id,0),amount,expected_day FROM commands WHERE id=?");
    query.Bind(1, id);
    const bool found = query.Row();
    if (!found) return std::nullopt;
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
    stored.command.amount = query.Integer(7);
    stored.command.expectedDay = query.Integer(8);
    SqliteStatement operations(*connection_, "SELECT operation_id FROM command_operations WHERE command_id=? ORDER BY operation_id");
    operations.Bind(1, id);
    while (operations.Row()) {
        const auto operationId = operations.Integer(0);
        stored.result.operationIds.push_back(operationId);
    }
    return stored;
}

void StorageSqlite::SaveCommand(const StoredCommand& stored)
{
    SqliteStatement insert(*connection_, "INSERT INTO commands VALUES(?,?,?,?,?,?,?,NULLIF(?,0),?,?)");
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
    insert.Bind(9, stored.command.amount);
    insert.Bind(10, stored.command.expectedDay);
    insert.Done();
    for (const auto id : stored.result.operationIds) {
        SqliteStatement link(*connection_, "INSERT INTO command_operations VALUES(?,?)");
        link.Bind(1, stored.command.id);
        link.Bind(2, id);
        link.Done();
    }
}
}
