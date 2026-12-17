#include <shop/Catalog.h>
#include <limits>

namespace shop {
GameState Catalog::InitialState()
{
    GameState state;
    state.cash = 1000000;
    state.revision = 1;
    Product bread{"bread", "Хлеб", 2000, 3500, 0};
    Product milk{"milk", "Молоко", 4000, 6500, 0};
    Product water{"water", "Вода", 1500, 2500, 0};
    state.products.push_back(bread);
    state.products.push_back(milk);
    state.products.push_back(water);
    for (const auto& product : state.products) {
        AutomationRule rule;
        rule.productId = product.id;
        state.rules.push_back(rule);
    }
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
        if (command.retailPrice == product.retailPrice) {
            decision.accepted = true;
            decision.code = "unchanged";
            decision.message = "Эта цена уже установлена.";
            return decision;
        }
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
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
