#pragma once
#include <shop/Contracts.h>

namespace shop {
class Reporting {
private:
    static Reconciliation ReconcilePoint(const ReplayState& replay, const GameState& current, std::int64_t operations);
    static std::int64_t Add(std::int64_t left, std::int64_t right);
    static void Compare(Reconciliation& result, const std::string& indicator, const std::string& productId, std::int64_t expected, std::int64_t actual);
public:
    static FinancialReport Start(std::int64_t fromDay, std::int64_t toDay, const GameState& current, const GameState& initial);
    static void Accumulate(FinancialReport& report, const Operation& operation, const GameState& after);
    static void Finish(FinancialReport& report);
    static Reconciliation Reconcile(const ReplayState& replay, const GameState& current, std::int64_t operations);
};
}
