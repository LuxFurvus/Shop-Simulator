#pragma once
#include <shop/IStorage.h>

namespace shop {
class DayProcessor {
private:
    static void Trade(IStorage& storage, GameState& state, const TradeCommand& command, const std::string& source);
public:
    static SimulationJob Run(IStorage& storage, const SimulationJob& job);
};
}
