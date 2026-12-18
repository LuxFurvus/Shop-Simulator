#include <gtest/gtest.h>
#include <shop/TradeRules.h>

namespace shop::tests {
class TradeRulesTest : public testing::Test {
protected:
    GameState state;
    TradeCommand command;

    void SetUp() override
    {
        state.cash = 10000;
        state.capacity = 100;

        Product product;
        product.id = "bread";
        product.name = "Хлеб";
        product.stock = 7;
        product.purchasePrice = 201;
        product.retailPrice = 351;
        state.products.push_back(product);

        command.productId = "bread";
        command.quantity = 3;
    }
};

// Поставка увеличивает запас на заказанное количество.
TEST_F(TradeRulesTest, SupplyIncreasesStock)
{
    command.type = CommandType::Supply;

    const auto decision = TradeRules::Evaluate(state, command);

    const auto stock = decision.state.products[0].stock;
    EXPECT_EQ(10, stock);
}

// Поставка уменьшает кассу на количество, умноженное на закупочную цену.
TEST_F(TradeRulesTest, SupplyDecreasesCash)
{
    command.type = CommandType::Supply;

    const auto decision = TradeRules::Evaluate(state, command);

    EXPECT_EQ(9397, decision.state.cash);
}

// Продажа уменьшает запас на проданное количество.
TEST_F(TradeRulesTest, SaleDecreasesStock)
{
    command.type = CommandType::Sale;

    const auto decision = TradeRules::Evaluate(state, command);

    const auto stock = decision.state.products[0].stock;
    EXPECT_EQ(4, stock);
}

// Продажа увеличивает кассу на количество, умноженное на розничную цену.
TEST_F(TradeRulesTest, SaleIncreasesCash)
{
    command.type = CommandType::Sale;

    const auto decision = TradeRules::Evaluate(state, command);

    EXPECT_EQ(11053, decision.state.cash);
}
}
