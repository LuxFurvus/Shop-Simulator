#pragma once
#include <shop/Contracts.h>

namespace shop {
class JournalReplay {
private:
    static void ApplyNetwork(ReplayState& replay, const Operation& operation);
    static void ApplyCurrent(ReplayState& replay, const Operation& operation);
    static void Check(ReplayState& replay, const Operation& operation, const std::string& indicator, const std::string& message, std::int64_t expected, std::int64_t actual);
    static void Require(ReplayState& replay, const Operation& operation, bool condition, const std::string& indicator, const std::string& message);
    static std::int64_t Add(std::int64_t left, std::int64_t right);
    static void Trade(ReplayState& replay, const Operation& operation, Product& product);
    static void Event(ReplayState& replay, const Operation& operation, Product* product);
    static void Rule(ReplayState& replay, const Operation& operation);
public:
    static void Apply(ReplayState& replay, const Operation& operation);
};
}
