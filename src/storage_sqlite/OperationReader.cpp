#include "OperationReader.h"

namespace shop {
std::string OperationReader::Select()
{
    return R"sql(SELECT o.id,o.day,o.point_id,o.type,o.source,o.total,
o.cash_before,o.cash_after,o.debt_before,o.debt_after,o.reason,
COALESCE(l.product_id,p.product_id,''),COALESCE(l.product_name,p.product_name,''),COALESCE(l.quantity,0),
COALESCE(l.price,0),COALESCE(l.stock_before,0),COALESCE(l.stock_after,0),
o.wallet_before,o.wallet_after,o.command_id,COALESCE(p.price_before,0),COALESCE(p.price_after,0),
l.operation_id IS NOT NULL,p.operation_id IS NOT NULL,COALESCE(p.product_id,''),o.model_version
FROM operations o LEFT JOIN operation_lines l ON l.operation_id=o.id LEFT JOIN price_changes p ON p.operation_id=o.id )sql";
}

Operation OperationReader::Read(SqliteStatement& query)
{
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
    operation.walletBefore = query.Integer(17);
    operation.walletAfter = query.Integer(18);
    operation.commandId = query.Text(19);
    operation.priceBefore = query.Integer(20);
    operation.priceAfter = query.Integer(21);
    const auto productLine = query.Integer(22);
    operation.hasProductLine = productLine != 0;
    const auto priceChange = query.Integer(23);
    operation.hasPriceChange = priceChange != 0;
    operation.priceProductId = query.Text(24);
    const auto version = query.Integer(25);
    operation.modelVersion = static_cast<int>(version);
    return operation;
}
}

namespace shop {
std::string OperationReader::JournalSelect()
{
    auto sql = Select();
    const auto position = sql.find("FROM operations o");
    sql.replace(position, 17, "FROM journal_entries o");
    return sql;
}
}
