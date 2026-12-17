#include "OperationReader.h"

namespace shop {
std::string OperationReader::Select()
{
    return R"sql(SELECT o.id,o.day,o.point_id,o.type,o.source,o.total,
o.cash_before,o.cash_after,o.debt_before,o.debt_after,o.reason,
COALESCE(l.product_id,p.product_id,a.product_id,''),COALESCE(l.product_name,p.product_name,a.product_name,''),COALESCE(l.quantity,0),
COALESCE(l.price,0),COALESCE(l.stock_before,0),COALESCE(l.stock_after,0),
o.wallet_before,o.wallet_after,o.command_id,COALESCE(p.price_before,0),COALESCE(p.price_after,0),
l.operation_id IS NOT NULL,p.operation_id IS NOT NULL,COALESCE(p.product_id,''),o.model_version,
a.operation_id IS NOT NULL,COALESCE(a.enabled_before,0),COALESCE(a.threshold_before,0),COALESCE(a.target_before,0),
COALESCE(a.enabled_after,0),COALESCE(a.threshold_after,0),COALESCE(a.target_after,0),
COALESCE(n.related_point_id,0),COALESCE(n.transfer_id,''),COALESCE(n.capacity_before,0),COALESCE(n.capacity_after,0),
COALESCE(n.rent_before,0),COALESCE(n.rent_after,0),COALESCE(n.stage_before,0),COALESCE(n.stage_after,0)
FROM operations o LEFT JOIN operation_lines l ON l.operation_id=o.id LEFT JOIN price_changes p ON p.operation_id=o.id LEFT JOIN rule_changes a ON a.operation_id=o.id LEFT JOIN network_effects n ON n.operation_id=o.id )sql";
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
    const auto ruleChange = query.Integer(26);
    operation.hasRuleChange = ruleChange != 0;
    operation.ruleBefore.pointId = operation.pointId;
    operation.ruleBefore.productId = operation.productId;
    const auto before = query.Integer(27);
    operation.ruleBefore.enabled = before != 0;
    operation.ruleBefore.threshold = query.Integer(28);
    operation.ruleBefore.target = query.Integer(29);
    operation.ruleAfter.pointId = operation.pointId;
    operation.ruleAfter.productId = operation.productId;
    const auto after = query.Integer(30);
    operation.ruleAfter.enabled = after != 0;
    operation.ruleAfter.threshold = query.Integer(31);
    operation.ruleAfter.target = query.Integer(32);
    operation.relatedPointId = query.Integer(33);
    operation.transferId = query.Text(34);
    operation.capacityBefore = query.Integer(35);
    operation.capacityAfter = query.Integer(36);
    operation.rentBefore = query.Integer(37);
    operation.rentAfter = query.Integer(38);
    const auto stageBefore = query.Integer(39);
    const auto stageAfter = query.Integer(40);
    operation.stageBefore = static_cast<DevelopmentStage>(stageBefore);
    operation.stageAfter = static_cast<DevelopmentStage>(stageAfter);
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
