#include <shop/Automation.h>
#include <limits>

namespace shop {
TradeDecision Automation::Change(const GameState& state, const AutomationCommand& command)
{
    TradeDecision decision;
    decision.state = state;
    const auto& rule = command.rule;
    decision.code = "invalid_rule";
    decision.message = "Для включённого правила требуется 1 ≤ порог ≤ цель ≤ вместимость. Значения должны быть целыми.";
    if (rule.pointId != state.pointId || rule.threshold < 0 || rule.target < rule.threshold || rule.target > state.capacity || (rule.enabled && rule.threshold == 0)) return decision;
    for (auto& current : decision.state.rules) {
        if (current.productId != rule.productId) continue;
        decision.accepted = true;
        if (current.enabled == rule.enabled && current.threshold == rule.threshold && current.target == rule.target) {
            decision.code = "unchanged";
            decision.message = "Это правило уже сохранено.";
            return decision;
        }
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        if (state.revision == maximum) {
            decision.accepted = false;
            decision.code = "overflow";
            decision.message = "Превышен допустимый счётчик изменений.";
            return decision;
        }
        current = rule;
        ++decision.state.revision;
        decision.recordEvent = true;
        decision.code = "ok";
        decision.message = "Правило автозакупки сохранено. Проверка выполняется при расчёте дня.";
        return decision;
    }
    decision.accepted = false;
    decision.code = "unknown_product";
    decision.message = "Товар отсутствует в ассортименте точки.";
    return decision;
}

std::optional<TradeCommand> Automation::Order(const GameState& state, const AutomationRule& rule, const std::string& commandId)
{
    if (!rule.enabled || rule.pointId != state.pointId) return std::nullopt;
    for (const auto& product : state.products) {
        if (product.id != rule.productId || product.stock >= rule.threshold) continue;
        TradeCommand order;
        order.id = commandId;
        order.pointId = state.pointId;
        order.type = CommandType::Supply;
        order.productId = rule.productId;
        order.quantity = rule.target - product.stock;
        return order;
    }
    return std::nullopt;
}
}
