#pragma once
#include <shop/Contracts.h>

namespace shop {
class Catalog {
public:
    static GameState InitialState();
    static std::vector<Product> Products();
    static void Expand(GameState& state, std::int64_t count);
    static TradeDecision ChangePrice(const GameState& state, const PriceChangeCommand& command);
};
}
