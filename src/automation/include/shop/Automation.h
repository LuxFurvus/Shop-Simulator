#pragma once
#include <shop/Contracts.h>

namespace shop {
class Automation {
public:
    static TradeDecision Change(const GameState& state, const AutomationCommand& command);
    static std::optional<TradeCommand> Order(const GameState& state, const AutomationRule& rule, const std::string& commandId);
};
}
