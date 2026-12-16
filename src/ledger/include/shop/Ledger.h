#pragma once
#include <shop/Contracts.h>

namespace shop {
class Ledger {
private:
    static Operation Base(const GameState& state, const Command& command, OperationType type);
    static void Check(ReplayState& replay, const std::string& indicator, const Operation& operation, std::int64_t expected, std::int64_t actual);
    static std::int64_t Add(std::int64_t left, std::int64_t right);
public:
    static Operation Opening(const GameState& state);
    static Operation FromDecision(const GameState& previous, const TradeCommand& command, const TradeDecision& decision);
    static std::vector<Operation> FromAction(const GameState& previous, const Command& command, const TradeDecision& decision);
    static ReplayState StartReplay(const GameState& initial);
    static void Replay(ReplayState& replay, const Operation& operation);
};
}
