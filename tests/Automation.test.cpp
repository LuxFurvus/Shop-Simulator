#include <gtest/gtest.h>
#include <shop/Automation.h>

namespace shop::tests {
class AutomationTest : public testing::Test {
protected:
    GameState state;
    AutomationCommand command;
    std::string orderId = "auto-order";

    void SetUp() override
    {
        Product product;
        product.id = "bread";
        product.stock = 7;
        state.products.push_back(product);
        state.capacity = 100;

        AutomationRule rule;
        rule.productId = "bread";
        state.rules.push_back(rule);

        command.id = "enable-rule";
        command.rule = rule;
        command.rule.enabled = true;
        command.rule.threshold = 8;
        command.rule.target = 20;
    }
};

// Настройка включает существующее правило товара.
TEST_F(AutomationTest, ChangeEnablesRule)
{
    // Подготовка
    const auto settings = command;
    // Выполнение
    const auto decision = Automation::Change(state, settings);
    // Проверка
    const auto enabled = decision.state.rules.at(0).enabled;
    EXPECT_TRUE(enabled);
}

// Настройка сохраняет порог пополнения 8 единиц.
TEST_F(AutomationTest, ChangeStoresThreshold)
{
    // Подготовка
    const auto settings = command;
    // Выполнение
    const auto decision = Automation::Change(state, settings);
    // Проверка
    const auto threshold = decision.state.rules.at(0).threshold;
    EXPECT_EQ(8, threshold);
}

// Настройка сохраняет целевой запас 20 единиц.
TEST_F(AutomationTest, ChangeStoresTarget)
{
    // Подготовка
    const auto settings = command;
    // Выполнение
    const auto decision = Automation::Change(state, settings);
    // Проверка
    const auto target = decision.state.rules.at(0).target;
    EXPECT_EQ(20, target);
}

// При запасе 7 правило заказывает 13 единиц до цели 20.
TEST_F(AutomationTest, OrderRequestsMissingQuantity)
{
    // Подготовка
    const auto rule = command.rule;
    // Выполнение
    const auto order = Automation::Order(state, rule, orderId);
    // Проверка
    const auto quantity = order.value().quantity;
    EXPECT_EQ(13, quantity);
}

// Автозаказ относится к товару настроенного правила.
TEST_F(AutomationTest, OrderSelectsRuleProduct)
{
    // Подготовка
    const auto rule = command.rule;
    // Выполнение
    const auto order = Automation::Order(state, rule, orderId);
    // Проверка
    const auto productId = order.value().productId;
    EXPECT_EQ("bread", productId);
}

// Автоматизация формирует команду поставки.
TEST_F(AutomationTest, OrderCreatesSupply)
{
    // Подготовка
    const auto rule = command.rule;
    // Выполнение
    const auto order = Automation::Order(state, rule, orderId);
    // Проверка
    const auto type = order.value().type;
    EXPECT_EQ(CommandType::Supply, type);
}
}
