#include <gtest/gtest.h>
#include <shop/Development.h>

namespace shop::tests {
class UpgradeTest : public testing::Test {
protected:
    GameState state;
    Command command;

    void StorePoint()
    {
        PointState point;
        point.id = state.pointId;
        point.name = state.pointName;
        point.cash = state.cash;
        point.capacity = state.capacity;
        point.rent = state.rent;
        point.revenue = state.revenue;
        point.products = state.products;
        point.rules = state.rules;
        state.points = {point};
    }

    void SetUp() override
    {
        state.stage = DevelopmentStage::Kiosk;
        state.pointName = "Ларёк № 1";
        state.cash = 1000000;
        state.day = 4;
        state.completedDays = 3;
        state.revenue = 500000;
        state.revision = 1;
        state.products = {
            {"bread", "Хлеб", 2000, 3500, 0},
            {"milk", "Молоко", 4000, 6500, 0},
            {"water", "Вода", 1500, 2500, 0}
        };
        for (const auto& product : state.products) {
            AutomationRule rule;
            rule.productId = product.id;
            state.rules.push_back(rule);
        }
        StorePoint();
        command.id = "upgrade";
        command.type = CommandType::Upgrade;
    }
};

class OpenPointTest : public UpgradeTest {
protected:
    void SetUp() override
    {
        UpgradeTest::SetUp();
        state.stage = DevelopmentStage::Store;
        state.pointName = "Магазин № 1";
        state.day = 8;
        state.completedDays = 7;
        state.revenue = 1500000;
        state.capacity = 400;
        state.rent = 15000;
        const std::vector<Product> additional = {
            {"tea", "Чай", 10000, 15000, 0},
            {"coffee", "Кофе", 18000, 27000, 0},
            {"cookies", "Печенье", 5000, 8000, 0}
        };
        for (const auto& product : additional) {
            state.products.push_back(product);
            AutomationRule rule;
            rule.productId = product.id;
            state.rules.push_back(rule);
        }
        StorePoint();
        command.id = "open-point";
        command.type = CommandType::OpenPoint;
    }
};

// Улучшение переводит ларёк на стадию магазина.
TEST_F(UpgradeTest, UpgradeChangesStageToStore)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    EXPECT_EQ(DevelopmentStage::Store, decision.state.stage);
}

// Улучшение списывает 200 000 копеек из кассы.
TEST_F(UpgradeTest, UpgradeChargesTwoHundredThousandKopecks)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    EXPECT_EQ(800000, decision.state.cash);
}

// После улучшения склад вмещает 400 единиц.
TEST_F(UpgradeTest, UpgradeIncreasesCapacity)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    EXPECT_EQ(400, decision.state.capacity);
}

// После улучшения аренда составляет 15 000 копеек в день.
TEST_F(UpgradeTest, UpgradeChangesRent)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    EXPECT_EQ(15000, decision.state.rent);
}

// Улучшение расширяет ассортимент до шести товаров.
TEST_F(UpgradeTest, UpgradeExpandsAssortment)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    const auto count = decision.state.products.size();
    EXPECT_EQ(6u, count);
}

// Открытие второй точки переводит бизнес на стадию сети.
TEST_F(OpenPointTest, OpeningChangesStageToNetwork)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    EXPECT_EQ(DevelopmentStage::Network, decision.state.stage);
}

// После открытия в сети работают две точки.
TEST_F(OpenPointTest, OpeningAddsSecondPoint)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    const auto count = decision.state.points.size();
    EXPECT_EQ(2u, count);
}

// Источник оплачивает открытие и стартовый перевод общей суммой 600 000 копеек.
TEST_F(OpenPointTest, OpeningDebitsSourceCash)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    const auto cash = decision.state.points.at(0).cash;
    EXPECT_EQ(400000, cash);
}

// Новая точка получает 100 000 копеек стартовых денег.
TEST_F(OpenPointTest, OpeningFundsNewPoint)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    const auto cash = decision.state.points.at(1).cash;
    EXPECT_EQ(100000, cash);
}

// Переход к сети расширяет ассортимент исходной точки до десяти товаров.
TEST_F(OpenPointTest, OpeningExpandsSourceAssortment)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    const auto& point = decision.state.points.at(0);
    const auto count = point.products.size();
    EXPECT_EQ(10u, count);
}

// Новая точка сети располагает ассортиментом из десяти товаров.
TEST_F(OpenPointTest, OpeningExpandsNewPointAssortment)
{
    // Подготовка
    const auto action = command;
    // Выполнение
    const auto decision = Development::Evaluate(state, action);
    // Проверка
    const auto& point = decision.state.points.at(1);
    const auto count = point.products.size();
    EXPECT_EQ(10u, count);
}
}
