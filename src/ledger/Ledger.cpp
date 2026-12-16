#include <shop/Ledger.h>

namespace shop {
Operation Ledger::Opening(const GameState& state)
{
    Operation operation;
    operation.day = state.day;
    operation.pointId = state.pointId;
    operation.source = "system";
    operation.type = OperationType::Opening;
    operation.total = state.cash;
    operation.cashAfter = state.cash;
    return operation;
}

Operation Ledger::FromDecision(const GameState& previous, const TradeCommand& command, const TradeDecision& decision)
{
    Operation operation;
    operation.day = previous.day;
    operation.pointId = previous.pointId;
    operation.source = "manual";
    operation.productId = command.productId;
    operation.quantity = command.quantity;
    operation.price = decision.price;
    operation.total = decision.accepted ? decision.total : 0;
    operation.cashBefore = previous.cash;
    operation.cashAfter = decision.state.cash;
    operation.debtBefore = previous.debt;
    operation.debtAfter = decision.state.debt;
    operation.type = command.type == CommandType::Supply ? OperationType::Supply : OperationType::Sale;
    if (!decision.accepted) {
        operation.type = OperationType::Unfulfilled;
        operation.reason = decision.message;
    }
    for (const auto& product : previous.products) {
        if (product.id == command.productId) {
            operation.productName = product.name;
            operation.stockBefore = product.stock;
        }
    }
    for (const auto& product : decision.state.products) {
        if (product.id == command.productId) {
            operation.stockAfter = product.stock;
        }
    }
    return operation;
}
}
