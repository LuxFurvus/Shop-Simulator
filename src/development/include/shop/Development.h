#pragma once
#include <shop/Contracts.h>

namespace shop {
class Development {
private:
    static std::string Money(std::int64_t value);
    static void Condition(DevelopmentPreview& preview, const std::string& code, std::int64_t current, std::int64_t required, bool fulfilled, const std::string& message);
    static Operation Event(const GameState& state, const Command& command, OperationType type);
public:
    static std::vector<DevelopmentPreview> Preview(const GameState& state, std::int64_t sourcePointId);
    static NetworkDecision Evaluate(const GameState& state, const Command& command);
};
}
