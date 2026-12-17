#include <shop/Development.h>
#include <shop/Catalog.h>
#include <shop/TradeRules.h>
#include <shop/StateModel.h>

namespace shop {
void Development::Condition(DevelopmentPreview& preview, const std::string& code, std::int64_t current, std::int64_t required, bool fulfilled, const std::string& message)
{
    DevelopmentCondition condition;
    condition.code = code;
    condition.current = current;
    condition.required = required;
    condition.fulfilled = fulfilled;
    condition.message = message;
    preview.conditions.push_back(condition);
    const std::string prefix = fulfilled ? "✓ " : "✗ ";
    preview.requirements.push_back(prefix + message);
    preview.available = preview.available && fulfilled;
}

std::vector<DevelopmentPreview> Development::Preview(const GameState& state, std::int64_t sourcePointId)
{
    auto selected = state;
    StateModel::Select(selected, sourcePointId);
    const auto network = StateModel::Scope(state, 0);
    std::vector<DevelopmentPreview> result;
    for (const bool upgrade : {true, false}) {
        DevelopmentPreview preview;
        preview.available = true;
        preview.title = upgrade ? "Магазин" : "Открыть торговую точку";
        preview.description = upgrade ? "6 товаров · 400 мест · аренда 150 ₽/день" : "До 3 точек · 10 товаров в каждой · 400 мест · аренда 150 ₽/день";
        preview.action = upgrade ? "upgrade" : "open-point";
        preview.cost = upgrade ? 200000 : 500000;
        preview.transfer = upgrade ? 0 : 100000;
        const bool stage = upgrade ? state.stage == DevelopmentStage::Kiosk : state.stage != DevelopmentStage::Kiosk;
        const std::string stageMessage = upgrade ? "Для улучшения требуется стадия ларька" : "Для открытия требуется стадия магазина или сети";
        const auto currentStage = static_cast<std::int64_t>(state.stage);
        const std::int64_t requiredStage = upgrade ? 0 : 1;
        Condition(preview, "stage", currentStage, requiredStage, stage, stageMessage);
        const std::int64_t days = upgrade ? 3 : 7;
        const std::int64_t revenue = upgrade ? 500000 : 1500000;
        const auto daysText = std::to_string(state.completedDays);
        const auto requiredDays = std::to_string(days);
        const auto revenueText = Money(network.revenue);
        const auto requiredRevenue = Money(revenue);
        Condition(preview, "days", state.completedDays, days, state.completedDays >= days, "Завершённые дни: " + daysText + " / " + requiredDays);
        Condition(preview, "revenue", network.revenue, revenue, network.revenue >= revenue, "Общая выручка: " + revenueText + " / " + requiredRevenue);
        for (const auto& point : state.points) {
            const bool clear = point.cash >= 0;
            const auto number = std::to_string(point.id);
            const auto cash = Money(point.cash);
            const auto message = clear ? "Точка № " + number + ": задолженности нет" : "Точка № " + number + ": касса " + cash + ", есть задолженность";
            Condition(preview, "debt", point.cash, 0, clear, message);
        }
        const auto needed = preview.cost + preview.transfer;
        const auto neededText = Money(needed);
        const auto cashText = Money(selected.cash);
        Condition(preview, "cash", selected.cash, needed, selected.cash >= needed, "Касса источника: " + cashText + "; требуется " + neededText);
        if (!upgrade) {
            const auto count = state.points.size();
            const auto points = static_cast<std::int64_t>(count);
            const auto number = std::to_string(points);
            const auto limit = points < 3 ? "Точек: " + number + " / 3" : "Точек: " + number + " / 3; достигнут предел";
            Condition(preview, "points", points, 3, points < 3, limit);
        }
        result.push_back(preview);
    }
    return result;
}

Operation Development::Event(const GameState& state, const Command& command, OperationType type)
{
    Operation event;
    event.type = type;
    event.day = state.day;
    event.pointId = state.pointId;
    event.commandId = command.id;
    event.source = "manual";
    event.cashBefore = state.cash;
    event.cashAfter = state.cash;
    event.walletBefore = state.wallet;
    event.walletAfter = state.wallet;
    event.capacityBefore = state.capacity;
    event.capacityAfter = state.capacity;
    event.rentBefore = state.rent;
    event.rentAfter = state.rent;
    event.stageBefore = state.stage;
    event.stageAfter = state.stage;
    return event;
}

NetworkDecision Development::Evaluate(const GameState& state, const Command& command)
{
    NetworkDecision result;
    result.state = state;
    auto& next = result.state;
    StateModel::Select(next, command.pointId);
    const auto previews = Preview(next, command.pointId);
    const bool upgrade = command.type == CommandType::Upgrade;
    const auto& preview = previews[upgrade ? 0 : 1];
    if (!preview.available) {
        result.code = "development_blocked";
        for (const auto& condition : preview.conditions) {
            if (!condition.fulfilled) result.message += condition.message + ". ";
        }
        return result;
    }
    auto event = Event(next, command, upgrade ? OperationType::PointUpgraded : OperationType::ExpansionExpense);
    event.total = preview.cost;
    next.cash -= preview.cost;
    event.cashAfter = next.cash;
    if (upgrade) {
        next.capacity = 400;
        next.rent = 15000;
        next.stage = DevelopmentStage::Store;
        next.pointName = "Магазин № 1";
        Catalog::Expand(next, 6);
        event.capacityAfter = next.capacity;
        event.rentAfter = next.rent;
        event.stageAfter = next.stage;
    }
    next.revision = StateModel::Add(next.revision, 1);
    StateModel::Store(next);
    result.operations.push_back(event);
    if (!upgrade) {
        const auto& last = next.points.back();
        const auto id = StateModel::Add(last.id, 1);
        PointState point;
        point.id = id;
        const auto number = std::to_string(id);
        point.name = "Магазин № " + number;
        point.openedDay = next.day;
        point.capacity = 400;
        point.rent = 15000;
        next.points.push_back(point);
        StateModel::Select(next, id);
        const std::int64_t count = next.stage == DevelopmentStage::Network ? 10 : 6;
        Catalog::Expand(next, count);
        auto opened = Event(next, command, OperationType::PointOpened);
        opened.relatedPointId = command.pointId;
        next.revision = StateModel::Add(next.revision, 1);
        StateModel::Store(next);
        result.operations.push_back(opened);
        Command transfer = command;
        transfer.type = CommandType::Transfer;
        transfer.targetPointId = id;
        transfer.amount = 100000;
        auto moved = TradeRules::Transfer(next, transfer);
        if (!moved.accepted) {
            result.state = state;
            result.operations.clear();
            result.code = moved.code;
            result.message = moved.message;
            return result;
        }
        next = moved.state;
        for (const auto& operation : moved.operations) result.operations.push_back(operation);
        if (next.stage == DevelopmentStage::Store) {
            auto changed = Event(next, command, OperationType::NetworkStageChanged);
            changed.stageAfter = DevelopmentStage::Network;
            const auto points = next.points;
            for (const auto& current : points) {
                StateModel::Select(next, current.id);
                Catalog::Expand(next, 10);
                StateModel::Store(next);
            }
            next.stage = DevelopmentStage::Network;
            next.revision = StateModel::Add(next.revision, 1);
            result.operations.push_back(changed);
        }
        StateModel::Select(next, command.pointId);
    }
    result.accepted = true;
    result.code = "ok";
    result.message = upgrade ? "Ларёк улучшен до магазина. Расход 2 000 ₽ сохранён." : "Новая точка открыта. Расход 5 000 ₽ и перевод 1 000 ₽ сохранены.";
    return result;
}
}

namespace shop {
std::string Development::Money(std::int64_t value)
{
    const auto whole = value / 100;
    const auto fraction = value % 100;
    const auto rubles = whole < 0 ? -whole : whole;
    const auto kopecks = fraction < 0 ? -fraction : fraction;
    const auto major = std::to_string(rubles);
    const auto minor = std::to_string(kopecks);
    const std::string sign = value < 0 ? "−" : "";
    const std::string padding = kopecks < 10 ? "0" : "";
    return sign + major + "," + padding + minor + " ₽";
}
}
