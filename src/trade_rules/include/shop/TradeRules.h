#pragma once
#include <shop/Contracts.h>

namespace shop {
class TradeRules {
private:
    static std::string Money(std::int64_t value);
public:
    static TradeDecision Evaluate(const GameState& state, const TradeCommand& command);
    static TradeDecision Withdraw(const GameState& state, const WithdrawalCommand& command);
    static NetworkDecision Transfer(const GameState& state, const Command& command);
    static TradeDecision EndDay(const GameState& state, const EndDayCommand& command);
};
}
