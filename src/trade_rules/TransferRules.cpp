#include <shop/TradeRules.h>
#include <shop/StateModel.h>
#include <limits>

namespace shop {
NetworkDecision TradeRules::Transfer(const GameState& state, const Command& command)
{
    NetworkDecision result;
    result.state = state;
    StateModel::Select(result.state, command.pointId);
    auto& next = result.state;
    StateModel::Select(next, command.targetPointId);
    const auto targetCash = next.cash;
    StateModel::Select(next, command.pointId);
    result.code = "invalid_transfer";
    result.message = "Выберите разные точки и положительную сумму перевода.";
    if (command.pointId == command.targetPointId || command.amount <= 0) return result;
    if (command.amount > next.cash) {
        result.code = "insufficient_cash";
        result.message = "В кассе источника недостаточно денег для перевода.";
        return result;
    }
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    if (targetCash > maximum - command.amount) {
        result.code = "overflow";
        result.message = "Касса получателя превысит допустимый размер.";
        return result;
    }
    Operation debit;
    debit.type = OperationType::TransferOut;
    debit.day = next.day;
    debit.pointId = command.pointId;
    debit.relatedPointId = command.targetPointId;
    debit.commandId = command.id;
    debit.transferId = command.id;
    debit.source = "manual";
    debit.total = command.amount;
    debit.cashBefore = next.cash;
    next.cash -= command.amount;
    debit.cashAfter = next.cash;
    debit.walletBefore = next.wallet;
    debit.walletAfter = next.wallet;
    next.revision = StateModel::Add(next.revision, 1);
    StateModel::Store(next);
    result.operations.push_back(debit);
    StateModel::Select(next, command.targetPointId);
    auto credit = debit;
    credit.type = OperationType::TransferIn;
    credit.pointId = command.targetPointId;
    credit.relatedPointId = command.pointId;
    credit.cashBefore = next.cash;
    next.cash = StateModel::Add(next.cash, command.amount);
    credit.cashAfter = next.cash;
    next.revision = StateModel::Add(next.revision, 1);
    StateModel::Store(next);
    result.operations.push_back(credit);
    StateModel::Select(next, command.pointId);
    result.accepted = true;
    result.code = "ok";
    result.message = "Денежный перевод сохранён. Результат сети и кошелёк не изменены.";
    return result;
}
}
