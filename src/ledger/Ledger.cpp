#include <shop/Ledger.h>
#include <limits>
#include <stdexcept>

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
    operation.debtBefore = state.debt;
    operation.debtAfter = state.debt;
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
        trade.type = command.type;
        trade.productId = command.productId;
        trade.quantity = command.quantity;
        auto operation = FromDecision(previous, trade, decision);
        operation.commandId = command.id;
        operation.walletBefore = previous.wallet;
        operation.walletAfter = previous.wallet;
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
            operation.productName = product.name;
            operation.priceBefore = product.retailPrice;
            operation.priceAfter = command.amount;
        }
        operations.push_back(operation);
    } else {
        auto accrued = Base(previous, command, OperationType::RentAccrued);
        accrued.total = 5000;
        accrued.debtAfter += 5000;
        operations.push_back(accrued);
        GameState intermediate = previous;
        intermediate.debt = accrued.debtAfter;
        const auto paid = previous.cash - decision.state.cash;
        if (paid > 0) {
            auto payment = Base(intermediate, command, OperationType::DebtPayment);
            payment.total = paid;
            payment.cashAfter = decision.state.cash;
            payment.debtAfter = decision.state.debt;
            operations.push_back(payment);
        }
        intermediate.cash = decision.state.cash;
        intermediate.debt = decision.state.debt;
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
    replay.state.debt = 0;
    replay.state.revenue = 0;
    replay.state.day = 1;
    replay.state.completedDays = 0;
    for (auto& product : replay.state.products) product.stock = 0;
    return replay;
}

void Ledger::Check(ReplayState& replay, const std::string& indicator, const Operation& operation, std::int64_t expected, std::int64_t actual)
{
    if (expected == actual) return;
    Discrepancy difference;
    difference.indicator = indicator;
    difference.productId = operation.productId;
    difference.operationId = operation.id;
    difference.expected = expected;
    difference.actual = actual;
    replay.discrepancies.push_back(difference);
}

std::int64_t Ledger::Add(std::int64_t left, std::int64_t right)
{
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    if ((right > 0 && left > maximum - right) || (right < 0 && left < minimum - right)) {
        throw std::runtime_error("Журнал содержит арифметическое переполнение. Сверка не завершена.");
    }
    return left + right;
}

void Ledger::Replay(ReplayState& replay, const Operation& operation)
{
    auto& state = replay.state;
    Check(replay, "day", operation, state.day, operation.day);
    Check(replay, "point", operation, state.pointId, operation.pointId);
    const std::int64_t ordered = operation.id > replay.lastId ? 1 : 0;
    Check(replay, "order", operation, 1, ordered);
    replay.lastId = operation.id;
    if (operation.type != OperationType::Opening) {
        const std::int64_t opened = replay.openingSeen ? 1 : 0;
        Check(replay, "missing_opening", operation, 1, opened);
    }
    if (replay.rentAccrued) {
        const std::int64_t next = operation.type == OperationType::DebtPayment || operation.type == OperationType::DayClosed ? 1 : 0;
        Check(replay, "closing_order", operation, 1, next);
        const std::int64_t sameCommand = operation.commandId == replay.closingCommandId ? 1 : 0;
        Check(replay, "closing_command", operation, 1, sameCommand);
    }
    Check(replay, "cash_before", operation, state.cash, operation.cashBefore);
    Check(replay, "debt_before", operation, state.debt, operation.debtBefore);
    Check(replay, "wallet_before", operation, state.wallet, operation.walletBefore);
    Product* selected = nullptr;
    for (auto& product : state.products) {
        if (product.id == operation.productId) selected = &product;
    }
    const bool trade = operation.type == OperationType::Supply || operation.type == OperationType::Sale || operation.type == OperationType::Unfulfilled;
    if (trade || operation.type == OperationType::PriceChange) {
        const std::int64_t found = selected == nullptr ? 0 : 1;
        Check(replay, "product", operation, 1, found);
    }
    if (selected != nullptr && trade) {
        Check(replay, "stock_before", operation, selected->stock, operation.stockBefore);
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        if (operation.quantity <= 0 || operation.price <= 0 || operation.quantity > maximum / operation.price) {
            Check(replay, "trade_arithmetic", operation, 1, 0);
            return;
        }
        const auto total = operation.quantity * operation.price;
        const bool supply = operation.type == OperationType::Supply;
        const auto historicalPrice = supply ? selected->purchasePrice : selected->retailPrice;
        Check(replay, "historical_price", operation, historicalPrice, operation.price);
        if (operation.type == OperationType::Unfulfilled) {
            Check(replay, "total", operation, 0, operation.total);
            const std::int64_t insufficient = operation.quantity > selected->stock ? 1 : 0;
            Check(replay, "unfulfilled_stock", operation, 1, insufficient);
        } else {
            Check(replay, "total", operation, total, operation.total);
            const auto cashDelta = supply ? -total : total;
            const auto stockDelta = supply ? operation.quantity : -operation.quantity;
            state.cash = Add(state.cash, cashDelta);
            selected->stock = Add(selected->stock, stockDelta);
            if (!supply) state.revenue = Add(state.revenue, total);
        }
        Check(replay, "stock_after", operation, selected->stock, operation.stockAfter);
    } else if (operation.type == OperationType::Opening) {
        const std::int64_t duplicate = replay.openingSeen ? 1 : 0;
        Check(replay, "duplicate_opening", operation, 0, duplicate);
        Check(replay, "opening_capital", operation, 1000000, operation.total);
        state.cash = Add(state.cash, operation.total);
        replay.openingSeen = true;
    } else if (operation.type == OperationType::Withdrawal) {
        state.cash = Add(state.cash, -operation.total);
        state.wallet = Add(state.wallet, operation.total);
    } else if (operation.type == OperationType::PriceChange && selected != nullptr) {
        Check(replay, "price_before", operation, selected->retailPrice, operation.priceBefore);
        const std::int64_t valid = operation.priceAfter >= selected->purchasePrice ? 1 : 0;
        Check(replay, "price_floor", operation, 1, valid);
        selected->retailPrice = operation.priceAfter;
    } else if (operation.type == OperationType::RentAccrued) {
        Check(replay, "rent_amount", operation, 5000, operation.total);
        const std::int64_t duplicate = replay.rentAccrued ? 1 : 0;
        Check(replay, "duplicate_rent", operation, 0, duplicate);
        state.debt = Add(state.debt, 5000);
        replay.rentAccrued = true;
        replay.closingCommandId = operation.commandId;
    } else if (operation.type == OperationType::DebtPayment) {
        const auto payment = state.cash < state.debt ? state.cash : state.debt;
        Check(replay, "payment", operation, payment, operation.total);
        const std::int64_t accrued = replay.rentAccrued && !replay.debtPaid ? 1 : 0;
        Check(replay, "payment_order", operation, 1, accrued);
        state.cash = Add(state.cash, -payment);
        state.debt = Add(state.debt, -payment);
        replay.debtPaid = true;
    } else if (operation.type == OperationType::DayClosed) {
        const std::int64_t accrued = replay.rentAccrued ? 1 : 0;
        Check(replay, "missing_rent", operation, 1, accrued);
        const auto unpaid = state.cash < state.debt ? state.cash : state.debt;
        Check(replay, "missing_payment", operation, 0, unpaid);
        state.day = Add(state.day, 1);
        state.completedDays = Add(state.completedDays, 1);
        replay.rentAccrued = false;
        replay.debtPaid = false;
        replay.closingCommandId.clear();
    }
    if (operation.type == OperationType::DayClosed || operation.type == OperationType::PriceChange) Check(replay, "total", operation, 0, operation.total);
    if (operation.type == OperationType::Supply || operation.type == OperationType::Sale || operation.type == OperationType::Unfulfilled || operation.type == OperationType::Withdrawal || operation.type == OperationType::PriceChange || operation.type == OperationType::DayClosed) {
        state.revision = Add(state.revision, 1);
    }
    Check(replay, "cash_after", operation, state.cash, operation.cashAfter);
    Check(replay, "debt_after", operation, state.debt, operation.debtAfter);
    Check(replay, "wallet_after", operation, state.wallet, operation.walletAfter);
    const std::int64_t nonnegative = state.cash >= 0 && state.debt >= 0 && state.wallet >= 0 ? 1 : 0;
    Check(replay, "nonnegative_balances", operation, 1, nonnegative);
    std::int64_t used = 0;
    for (const auto& product : state.products) {
        used = Add(used, product.stock);
        const std::int64_t valid = product.stock >= 0 && product.stock <= state.capacity ? 1 : 0;
        Check(replay, "stock_bounds", operation, 1, valid);
    }
    const std::int64_t capacity = used <= state.capacity ? 1 : 0;
    Check(replay, "capacity", operation, 1, capacity);
}
}
