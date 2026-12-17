#include <shop/Catalog.h>
#include <limits>
#include <shop/StateModel.h>

namespace shop {
GameState Catalog::InitialState()
{
    GameState state;
    state.revision = 1;
    PointState point;
    point.name = "Ларёк № 1";
    state.points.push_back(point);
    StateModel::Select(state, 1);
    state.cash = 1000000;
    Expand(state, 3);
    StateModel::Store(state);
    return state;
}

TradeDecision Catalog::ChangePrice(const GameState& state, const PriceChangeCommand& command)
{
    TradeDecision decision;
    decision.state = state;
    decision.code = "unknown_product";
    decision.message = "Такого товара нет в ассортименте.";
    for (auto& product : decision.state.products) {
        if (product.id != command.productId) continue;
        if (command.retailPrice < product.purchasePrice) {
            decision.code = "price_below_purchase";
            decision.message = "Розничная цена не может быть ниже закупочной.";
            return decision;
        }
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        const auto priceLimit = product.purchasePrice > maximum / 2 ? maximum : product.purchasePrice * 2;
        if (command.retailPrice > priceLimit) {
            const auto rubles = std::to_string(priceLimit / 100);
            const auto kopecks = priceLimit % 100;
            const auto fraction = std::to_string(kopecks);
            const std::string padding = kopecks < 10 ? "0" : "";
            decision.code = "price_above_limit";
            decision.message = "Наценка не может превышать 100%. Максимальная розничная цена: " + rubles + "," + padding + fraction + " ₽.";
            return decision;
        }
        if (command.retailPrice == product.retailPrice) {
            decision.accepted = true;
            decision.code = "unchanged";
            decision.message = "Эта цена уже установлена.";
            return decision;
        }
        if (state.revision == maximum) {
            decision.code = "overflow";
            decision.message = "Действие превышает допустимые числовые пределы.";
            return decision;
        }
        product.retailPrice = command.retailPrice;
        ++decision.state.revision;
        decision.accepted = true;
        decision.recordEvent = true;
        decision.code = "ok";
        decision.message = "Новая цена сохранена. История продаж не изменена.";
        return decision;
    }
    return decision;
}
}

namespace shop {
std::vector<Product> Catalog::Products()
{
    return {
        {"bread", "Хлеб", 2000, 3500, 0}, {"milk", "Молоко", 4000, 6500, 0},
        {"water", "Вода", 1500, 2500, 0}, {"tea", "Чай", 10000, 15000, 0},
        {"coffee", "Кофе", 18000, 27000, 0}, {"cookies", "Печенье", 5000, 8000, 0},
        {"juice", "Сок", 4500, 7500, 0}, {"rice", "Рис", 6000, 9500, 0},
        {"soap", "Мыло", 3500, 6000, 0}, {"noodles", "Лапша", 2500, 4500, 0}
    };
}

void Catalog::Expand(GameState& state, std::int64_t count)
{
    const auto catalog = Products();
    std::int64_t index = 0;
    for (const auto& product : catalog) {
        if (index++ >= count) break;
        bool exists = false;
        for (const auto& current : state.products) {
            if (current.id == product.id) exists = true;
        }
        if (exists) continue;
        state.products.push_back(product);
        AutomationRule rule;
        rule.pointId = state.pointId;
        rule.productId = product.id;
        state.rules.push_back(rule);
    }
}
}
