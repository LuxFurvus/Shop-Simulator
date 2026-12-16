#pragma once
#include <shop/Contracts.h>

namespace shop {
class TradeRules {
private:
    static std::string Money(std::int64_t value);
public:
    static TradeDecision Evaluate(const GameState& state, const TradeCommand& command);
};
}
