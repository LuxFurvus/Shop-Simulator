#include <gtest/gtest.h>
#include <shop/Reporting.h>

namespace shop::tests {
class ReportingTest : public testing::Test {
private:
    std::int64_t nextId_ = 1;
    std::vector<Operation> journal_;
    std::vector<GameState> after_;
protected:
    GameState current;
    ReplayState restored;
private:
    void StorePoint()
    {
        auto& point = current.points.at(0);
        point.cash = current.cash;
        point.revenue = current.revenue;
        point.products = current.products;
    }

    void Append(OperationType type, std::size_t productIndex)
    {
        Operation operation;
        operation.id = nextId_++;
        operation.day = current.day;
        operation.pointId = 1;
        operation.type = type;
        operation.source = "system";
        const auto number = std::to_string(current.day);
        operation.commandId = "day-" + number;
        operation.cashBefore = current.cash;
        if (type == OperationType::Opening) {
            operation.total = 1000000;
            current.cash = 1000000;
        } else if (type == OperationType::Supply || type == OperationType::Sale) {
            auto& product = current.products.at(productIndex);
            const bool supply = type == OperationType::Supply;
            operation.source = supply ? "automation" : "simulation";
            operation.hasProductLine = true;
            operation.productId = product.id;
            operation.productName = product.name;
            operation.quantity = supply ? 10 : 1;
            operation.price = supply ? product.purchasePrice : product.retailPrice;
            operation.total = operation.quantity * operation.price;
            operation.stockBefore = product.stock;
            current.cash += supply ? -operation.total : operation.total;
            product.stock += supply ? operation.quantity : -operation.quantity;
            if (!supply) current.revenue += operation.total;
            operation.stockAfter = product.stock;
            ++current.revision;
        } else if (type == OperationType::RentAccrued) {
            operation.total = 5000;
            current.cash -= 5000;
        } else if (type == OperationType::DayClosed) {
            ++current.revision;
        } else if (type == OperationType::NetworkDayClosed) {
            operation.nextDay = current.day + 1;
            ++current.day;
            ++current.completedDays;
            ++current.revision;
        }
        operation.cashAfter = current.cash;
        operation.cashDelta = operation.cashAfter - operation.cashBefore;
        StorePoint();
        journal_.push_back(operation);
        after_.push_back(current);
    }

    void PrepareExpectedState()
    {
        restored.state = current;
        restored.state.cash = 5500000;
        restored.state.revenue = 12500000;
        restored.state.day = 101;
        restored.state.completedDays = 100;
        restored.state.revision = 3501;
        auto& point = restored.state.points.at(0);
        point.cash = 5500000;
        point.revenue = 12500000;
        restored.openingSeen = true;
        restored.lastId = 3601;
    }

    void PrepareJournal()
    {
        Append(OperationType::Opening, 0);
        for (int day = 0; day < 100; ++day) {
            for (std::size_t product = 0; product < 3; ++product) Append(OperationType::Supply, product);
            for (std::size_t product = 0; product < 3; ++product) {
                for (int sale = 0; sale < 10; ++sale) Append(OperationType::Sale, product);
            }
            Append(OperationType::RentAccrued, 0);
            Append(OperationType::DayClosed, 0);
            Append(OperationType::NetworkDayClosed, 0);
        }
    }
protected:
    void SetUp() override
    {
        current.pointName = "Ларёк № 1";
        current.revision = 1;
        current.products = {
            {"bread", "Хлеб", 2000, 3500, 0},
            {"milk", "Молоко", 4000, 6500, 0},
            {"water", "Вода", 1500, 2500, 0}
        };
        for (const auto& product : current.products) {
            AutomationRule rule;
            rule.productId = product.id;
            current.rules.push_back(rule);
        }
        PointState point;
        point.name = current.pointName;
        point.products = current.products;
        point.rules = current.rules;
        current.points.push_back(point);
        PrepareExpectedState();
        PrepareJournal();
    }

    FinancialReport CalculateReport(std::int64_t lastDay) const
    {
        FinancialReport report;
        report.pointId = 1;
        report.fromDay = 1;
        report.toDay = lastDay;
        const auto count = journal_.size();
        for (std::size_t index = 0; index < count; ++index) {
            const auto& operation = journal_.at(index);
            const auto& after = after_.at(index);
            Reporting::Accumulate(report, operation, after);
        }
        Reporting::Finish(report);
        return report;
    }
};

// Отчёт за сто дней суммирует выручку 12 500 000 копеек.
TEST_F(ReportingTest, HundredDaysAccumulateRevenue)
{
    // Подготовка
    const std::int64_t lastDay = 100;
    // Выполнение
    const auto report = CalculateReport(lastDay);
    // Проверка
    EXPECT_EQ(12500000, report.revenue);
}

// Отчёт за сто дней суммирует закупки на 7 500 000 копеек.
TEST_F(ReportingTest, HundredDaysAccumulatePurchases)
{
    // Подготовка
    const std::int64_t lastDay = 100;
    // Выполнение
    const auto report = CalculateReport(lastDay);
    // Проверка
    EXPECT_EQ(7500000, report.purchases);
}

// Отчёт за сто дней учитывает аренду 500 000 копеек.
TEST_F(ReportingTest, HundredDaysAccumulateRent)
{
    // Подготовка
    const std::int64_t lastDay = 100;
    // Выполнение
    const auto report = CalculateReport(lastDay);
    // Проверка
    EXPECT_EQ(500000, report.rent);
}

// После вычета закупок и аренды результат равен 4 500 000 копеек.
TEST_F(ReportingTest, HundredDaysCalculateFinancialResult)
{
    // Подготовка
    const std::int64_t lastDay = 100;
    // Выполнение
    const auto report = CalculateReport(lastDay);
    // Проверка
    EXPECT_EQ(4500000, report.result);
}

// Состояние после ста дней совпадает с независимо заданным эталоном сверки.
TEST_F(ReportingTest, HundredDaysReconcileMatchingState)
{
    // Подготовка
    const std::int64_t operationCount = 3601;
    // Выполнение
    const auto result = Reporting::Reconcile(restored, current, operationCount);
    // Проверка
    EXPECT_TRUE(result.matched);
}
}
