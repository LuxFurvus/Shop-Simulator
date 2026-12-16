#pragma once
#include <shop/Contracts.h>

namespace shop {
class Catalog {
public:
    static GameState InitialState();
    static TradeDecision ChangePrice(const GameState& state, const PriceChangeCommand& command);
};
}
