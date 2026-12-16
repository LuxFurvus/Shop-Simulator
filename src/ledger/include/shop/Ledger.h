#pragma once
#include <shop/Contracts.h>

namespace shop {
class Ledger {
public:
    static Operation Opening(const GameState& state);
    static Operation FromDecision(const GameState& previous, const TradeCommand& command, const TradeDecision& decision);
};
}
