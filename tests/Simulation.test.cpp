#include <gtest/gtest.h>
#include <shop/Simulation.h>
#include <array>
#include <locale>
#include <random>
#include <sstream>

namespace shop::tests {
class SimulationTest : public testing::Test {
protected:
    std::vector<Product> products;
    RandomState random;
    std::vector<DemandWeight> weights;
    std::array<std::int64_t, 3> counts{};
    std::int64_t total = 0;

    void SetUp() override
    {
        products = {
            {"bread", "Хлеб", 2000, 3500, 0},
            {"milk", "Молоко", 4000, 6500, 0},
            {"water", "Вода", 1500, 2500, 0}
        };
        std::mt19937_64 engine(42);
        std::ostringstream output;
        const auto locale = std::locale::classic();
        output.imbue(locale);
        output << engine;
        random.engine = output.str();
    }

    void GenerateDays(std::int64_t days, bool adaptive)
    {
        for (std::int64_t day = 0; day < days; ++day) {
            const auto batch = Simulation::Customers(products, random, adaptive, weights);
            random = batch.random;
            for (const auto& productId : batch.products) {
                ++total;
                if (productId == "bread") ++counts[0];
                else if (productId == "milk") ++counts[1];
                else if (productId == "water") ++counts[2];
            }
        }
    }
};

class AdaptiveSimulationTest : public SimulationTest {
protected:
    void SetUp() override
    {
        SimulationTest::SetUp();
        products.resize(2);
        weights = {
            {"bread", 2.0, 0.8, 16.0},
            {"milk", 0.5, 0.2, 4.0}
        };
    }
};

// Сто дней без адаптации создают 3 000 запросов покупателей.
TEST_F(SimulationTest, HundredDaysGenerateThreeThousandRequests)
{
    // Подготовка
    const std::int64_t days = 100;
    // Выполнение
    GenerateDays(days, false);
    // Проверка
    EXPECT_EQ(3000, total);
}

// Без адаптации на хлеб приходится по 10 запросов в день.
TEST_F(SimulationTest, HundredDaysRequestBreadOneThousandTimes)
{
    // Подготовка
    const std::int64_t days = 100;
    // Выполнение
    GenerateDays(days, false);
    // Проверка
    const auto bread = counts[0];
    EXPECT_EQ(1000, bread);
}

// Без адаптации на молоко приходится по 10 запросов в день.
TEST_F(SimulationTest, HundredDaysRequestMilkOneThousandTimes)
{
    // Подготовка
    const std::int64_t days = 100;
    // Выполнение
    GenerateDays(days, false);
    // Проверка
    const auto milk = counts[1];
    EXPECT_EQ(1000, milk);
}

// Без адаптации на воду приходится по 10 запросов в день.
TEST_F(SimulationTest, HundredDaysRequestWaterOneThousandTimes)
{
    // Подготовка
    const std::int64_t days = 100;
    // Выполнение
    GenerateDays(days, false);
    // Проверка
    const auto water = counts[2];
    EXPECT_EQ(1000, water);
}

// При фиксированном seed товар с весом 2 выбирается чаще товара с весом 0,5.
TEST_F(AdaptiveSimulationTest, HigherWeightGetsMoreRequestsOverHundredDays)
{
    // Подготовка
    const std::int64_t days = 100;
    // Выполнение
    GenerateDays(days, true);
    // Проверка
    const auto bread = counts[0];
    const auto milk = counts[1];
    EXPECT_GT(bread, milk);
}
}
