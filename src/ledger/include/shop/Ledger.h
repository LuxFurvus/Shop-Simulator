#pragma once
#include <shop/Contracts.h>

namespace shop {
class Ledger {
private:
    static Operation Base(const GameState& state, const Command& command, OperationType type);
    static std::int64_t Difference(std::int64_t after, std::int64_t before);
public:
    static Operation Opening(const GameState& state);
    static Operation FromDecision(const GameState& previous, const TradeCommand& command, const TradeDecision& decision);
    static std::vector<Operation> FromAction(const GameState& previous, const Command& command, const TradeDecision& decision);
    static ReplayState StartReplay(const GameState& initial);
    static void Replay(ReplayState& replay, const Operation& operation);
    static void AddEffects(Operation& operation);
};
}
