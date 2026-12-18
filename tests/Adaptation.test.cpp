#include <gtest/gtest.h>
#include <shop/Adaptation.h>

namespace shop::tests {
class AdaptationLearningTest : public testing::Test {
protected:
    DemandDay facts;

    void SetUp() override
    {
        facts.pointId = 1;
        facts.productId = "bread";
        facts.enabled = true;
        facts.startingStock = 40;
        facts.manualSales = 10;
        facts.simulatedSales = 10;
        facts.requests = 10;
    }

    DemandParameters LearnDays(std::int64_t days)
    {
        for (std::int64_t day = 1; day <= days; ++day) {
            facts.day = day;
            const auto result = Adaptation::Learn(facts);
            facts.before = result.after;
        }
        return facts.before;
    }
};

class AdaptationWeightsTest : public testing::Test {
protected:
    AdaptationSnapshot snapshot;

    void SetUp() override
    {
        snapshot.enabled = true;
        DemandItem popular;
        popular.productId = "bread";
        popular.parameters.average = 20.0;
        popular.parameters.coefficient = 2.0;
        popular.parameters.suitableDays = 3;
        snapshot.items.push_back(popular);

        DemandItem rare;
        rare.productId = "milk";
        rare.parameters.average = 5.0;
        rare.parameters.coefficient = 0.5;
        rare.parameters.suitableDays = 3;
        snapshot.items.push_back(rare);
    }
};

// Три дня с продажами по 20 дают среднее 14,88.
TEST_F(AdaptationLearningTest, ThreeDaysUpdateAverage)
{
    // Подготовка
    const std::int64_t days = 3;
    // Выполнение
    const auto parameters = LearnDays(days);
    // Проверка
    EXPECT_NEAR(14.88, parameters.average, 1e-12);
}

// Все три дня без дефицита учитываются в обучении.
TEST_F(AdaptationLearningTest, ThreeDaysIncreaseSuitableCount)
{
    // Подготовка
    const std::int64_t days = 3;
    // Выполнение
    const auto parameters = LearnDays(days);
    // Проверка
    EXPECT_EQ(3, parameters.suitableDays);
}

// После трёх подходящих дней коэффициент становится 1,488.
TEST_F(AdaptationLearningTest, ThreeDaysIncreaseCoefficient)
{
    // Подготовка
    const std::int64_t days = 3;
    // Выполнение
    const auto parameters = LearnDays(days);
    // Проверка
    EXPECT_NEAR(1.488, parameters.coefficient, 1e-12);
}

// Вес 2 при сумме весов 2,5 даёт вероятность 0,8.
TEST_F(AdaptationWeightsTest, LargerCoefficientGetsHigherProbability)
{
    // Подготовка
    const auto demand = snapshot;
    // Выполнение
    const auto weights = Adaptation::Weights(demand);
    // Проверка
    const auto probability = weights.at(0).probability;
    EXPECT_NEAR(0.8, probability, 1e-12);
}

// Вес 0,5 при сумме весов 2,5 даёт вероятность 0,2.
TEST_F(AdaptationWeightsTest, SmallerCoefficientGetsLowerProbability)
{
    // Подготовка
    const auto demand = snapshot;
    // Выполнение
    const auto weights = Adaptation::Weights(demand);
    // Проверка
    const auto probability = weights.at(1).probability;
    EXPECT_NEAR(0.2, probability, 1e-12);
}
}
