#include <shop/Ledger.h>
#include "JournalReplay.h"
#include <limits>
#include <stdexcept>
#include <shop/StateModel.h>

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
    operation.hasProductLine = true;
    operation.quantity = command.quantity;
    operation.price = decision.price;
    operation.total = decision.accepted ? decision.total : 0;
    operation.cashBefore = previous.cash;
    operation.cashAfter = decision.state.cash;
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

namespace shop {
Operation Ledger::Base(const GameState& state, const Command& command, OperationType type)
{
    Operation operation;
    operation.day = state.day;
    operation.pointId = state.pointId;
    operation.commandId = command.id;
    operation.source = command.type == CommandType::EndDay ? "system" : "manual";
    operation.type = type;
    operation.cashBefore = state.cash;
    operation.cashAfter = state.cash;
    operation.walletBefore = state.wallet;
    operation.walletAfter = state.wallet;
    return operation;
}

std::vector<Operation> Ledger::FromAction(const GameState& previous, const Command& command, const TradeDecision& decision)
{
    std::vector<Operation> operations;
    if (command.type == CommandType::Supply || command.type == CommandType::Sale) {
        TradeCommand trade;
        trade.id = command.id;
        trade.pointId = previous.pointId;
        trade.type = command.type;
        trade.productId = command.productId;
        trade.quantity = command.quantity;
        auto operation = FromDecision(previous, trade, decision);
        operation.commandId = command.id;
        operation.walletBefore = previous.wallet;
        operation.walletAfter = previous.wallet;
        operations.push_back(operation);
    } else if (command.type == CommandType::Automation) {
        auto operation = Base(previous, command, OperationType::AutomationRuleChanged);
        operation.productId = command.productId;
        operation.hasRuleChange = true;
        for (const auto& product : previous.products) {
            if (product.id == command.productId) operation.productName = product.name;
        }
        for (const auto& rule : previous.rules) {
            if (rule.productId == command.productId) operation.ruleBefore = rule;
        }
        for (const auto& rule : decision.state.rules) {
            if (rule.productId == command.productId) operation.ruleAfter = rule;
        }
        operations.push_back(operation);
    } else if (command.type == CommandType::Withdraw) {
        auto operation = Base(previous, command, OperationType::Withdrawal);
        operation.total = command.amount;
        operation.cashAfter = decision.state.cash;
        operation.walletAfter = decision.state.wallet;
        operations.push_back(operation);
    } else if (command.type == CommandType::Price) {
        auto operation = Base(previous, command, OperationType::PriceChange);
        for (const auto& product : previous.products) {
            if (product.id != command.productId) continue;
            operation.productId = product.id;
            operation.hasPriceChange = true;
            operation.priceProductId = product.id;
            operation.productName = product.name;
            operation.priceBefore = product.retailPrice;
            operation.priceAfter = command.amount;
        }
        operations.push_back(operation);
    } else {
        auto accrued = Base(previous, command, OperationType::RentAccrued);
        accrued.total = previous.rent;
        accrued.cashAfter = decision.state.cash;
        operations.push_back(accrued);
        GameState intermediate = decision.state;
        intermediate.day = previous.day;
        const auto closed = Base(intermediate, command, OperationType::DayClosed);
        operations.push_back(closed);
    }
    return operations;
}

ReplayState Ledger::StartReplay(const GameState& initial)
{
    ReplayState replay;
    replay.state = initial;
    replay.state.cash = 0;
    replay.state.wallet = 0;
    replay.state.revenue = 0;
    replay.state.day = 1;
    replay.state.completedDays = 0;
    for (auto& product : replay.state.products) product.stock = 0;
    StateModel::Store(replay.state);
    return replay;
}

std::int64_t Ledger::Difference(std::int64_t after, std::int64_t before)
{
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    if ((before > 0 && after < minimum + before) || (before < 0 && after > maximum + before)) {
        throw std::overflow_error("Изменение суммы не помещается в допустимый диапазон.");
    }
    return after - before;
}

void Ledger::AddEffects(Operation& operation)
{
    operation.cashDelta = Difference(operation.cashAfter, operation.cashBefore);
    operation.debtDelta = Difference(operation.debtAfter, operation.debtBefore);
    operation.walletDelta = Difference(operation.walletAfter, operation.walletBefore);
    if (operation.type == OperationType::NetworkDayClosed || (operation.type == OperationType::DayClosed && operation.modelVersion < 5)) {
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        if (operation.day == maximum) throw std::overflow_error("Некорректный переход игрового дня.");
        operation.nextDay = operation.day + 1;
    }
}

void Ledger::Replay(ReplayState& replay, const Operation& operation)
{
    if (!replay.complete) return;
    try {
        JournalReplay::Apply(replay, operation);
    } catch (const std::overflow_error& error) {
        Discrepancy difference;
        difference.indicator = "arithmetic_overflow";
        difference.message = error.what();
        difference.hasValues = false;
        difference.operationId = operation.id;
        difference.productId = operation.productId;
        difference.pointId = operation.pointId;
        replay.discrepancies.push_back(difference);
        replay.complete = false;
    } catch (const std::invalid_argument& error) {
        Discrepancy difference;
        difference.indicator = "invalid_reference";
        difference.message = error.what();
        difference.hasValues = false;
        difference.operationId = operation.id;
        difference.pointId = operation.pointId;
        difference.productId = operation.productId;
        replay.discrepancies.push_back(difference);
        replay.complete = false;
    }
}
}
