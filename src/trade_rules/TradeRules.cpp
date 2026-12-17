#include <shop/TradeRules.h>
#include <limits>

namespace shop {
std::string TradeRules::Money(std::int64_t value)
{
    const auto quotient = value / 100;
    const auto remainder = value % 100;
    const auto rubles = quotient < 0 ? -quotient : quotient;
    const auto kopecks = remainder < 0 ? -remainder : remainder;
    const std::string sign = value < 0 ? "−" : "";
    const auto rubleText = std::to_string(rubles);
    const auto kopeckText = std::to_string(kopecks);
    const auto padding = kopecks < 10 ? "0" : "";
    return sign + rubleText + "," + padding + kopeckText + " ₽";
}

TradeDecision TradeRules::Evaluate(const GameState& state, const TradeCommand& command)
{
    TradeDecision decision;
    decision.state = state;
    decision.code = "invalid_quantity";
    decision.message = "Количество должно быть положительным целым числом не больше 2 147 483 647.";
    if (command.quantity <= 0 || command.quantity > 2147483647) {
        return decision;
    }
    Product* selected = nullptr;
    std::int64_t used = 0;
    for (auto& product : decision.state.products) {
        used += product.stock;
        if (product.id == command.productId) {
            selected = &product;
        }
    }
    if (selected == nullptr) {
        decision.code = "unknown_product";
        decision.message = "Такого товара нет в ассортименте точки.";
        return decision;
    }
    const bool supply = command.type == CommandType::Supply;
    const auto price = supply ? selected->purchasePrice : selected->retailPrice;
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    if (price <= 0 || command.quantity > maximum / price || state.revision == maximum) {
        decision.code = "overflow";
        decision.message = "Действие превышает допустимые числовые пределы.";
        return decision;
    }
    const auto total = price * command.quantity;
    decision.price = price;
    decision.total = total;
    if (supply && total > state.cash) {
        const auto required = Money(total);
        const auto available = Money(state.cash);
        decision.code = "insufficient_cash";
        decision.message = "Недостаточно денег: требуется " + required + ", в кассе " + available + ".";
        return decision;
    }
    if (supply && command.quantity > state.capacity - used) {
        const auto projected = used + command.quantity;
        const auto projectedText = std::to_string(projected);
        const auto capacityText = std::to_string(state.capacity);
        decision.code = "capacity_exceeded";
        decision.message = "Недостаточно места: после поставки было бы " + projectedText + "/" + capacityText + " единиц.";
        return decision;
    }
    if (!supply && command.quantity > selected->stock) {
        const auto available = std::to_string(selected->stock);
        const auto requested = std::to_string(command.quantity);
        decision.code = "insufficient_stock";
        decision.message = "Покупатель ушёл без покупки: доступно " + available + ", требуется " + requested + ".";
        decision.recordEvent = true;
        ++decision.state.revision;
        return decision;
    }
    if (!supply && (state.cash > maximum - total || total > maximum - state.revenue)) {
        decision.code = "overflow";
        decision.message = "Продажа превышает допустимый размер кассы или выручки.";
        return decision;
    }
    decision.accepted = true;
    decision.recordEvent = true;
    decision.code = "ok";
    decision.message = supply ? "Поставка принята и сохранена." : "Покупатель обслужен. Продажа сохранена.";
    if (supply) {
        decision.state.cash -= total;
        selected->stock += command.quantity;
    } else {
        decision.state.cash += total;
        decision.state.revenue += total;
        selected->stock -= command.quantity;
    }
    ++decision.state.revision;
    return decision;
}
}

namespace shop {
TradeDecision TradeRules::Withdraw(const GameState& state, const WithdrawalCommand& command)
{
    TradeDecision decision;
    decision.state = state;
    decision.code = "invalid_amount";
    decision.message = "Сумма изъятия должна быть положительной.";
    if (command.amount <= 0) return decision;
    if (command.amount > state.cash) {
        decision.code = "insufficient_cash";
        decision.message = "В кассе недостаточно денег для изъятия.";
        return decision;
    }
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    if (command.amount > maximum - state.wallet || state.revision == maximum) {
        decision.code = "overflow";
        decision.message = "Действие превышает допустимые числовые пределы.";
        return decision;
    }
    decision.state.cash -= command.amount;
    decision.state.wallet += command.amount;
    ++decision.state.revision;
    decision.accepted = true;
    decision.recordEvent = true;
    decision.code = "ok";
    decision.message = "Деньги переведены из кассы в личный кошелёк.";
    return decision;
}

TradeDecision TradeRules::EndDay(const GameState& state, const EndDayCommand& command)
{
    TradeDecision decision;
    decision.state = state;
    if (command.expectedDay != state.day) {
        decision.code = "stale_day";
        decision.message = "Этот день уже завершён. Обновите состояние игры.";
        return decision;
    }
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    if (state.cash < minimum + state.rent || state.day == maximum || state.completedDays == maximum || state.revision == maximum) {
        decision.code = "overflow";
        decision.message = "Завершение дня превышает допустимые числовые пределы.";
        return decision;
    }
    decision.state.cash -= state.rent;
    ++decision.state.day;
    ++decision.state.completedDays;
    ++decision.state.revision;
    decision.accepted = true;
    decision.recordEvent = true;
    decision.code = "ok";
    const auto cash = Money(decision.state.cash);
    const auto rent = Money(state.rent);
    decision.message = "День завершён. Списана аренда " + rent + "; касса " + cash + ".";
    return decision;
}
}
