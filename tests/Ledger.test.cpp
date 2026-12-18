#include <gtest/gtest.h>
#include <shop/Ledger.h>

namespace shop::tests {
class LedgerTest : public testing::Test {
private:
    std::int64_t nextId_ = 1;
protected:
    ReplayState replay;
    std::vector<Operation> journal;
    std::vector<std::int64_t> expectedStocks{0, 0, 0};
private:
    Operation Event(OperationType type, std::int64_t day, std::int64_t cash)
    {
        Operation operation;
        operation.id = nextId_++;
        operation.type = type;
        operation.day = day;
        operation.pointId = 1;
        operation.source = "system";
        const auto number = std::to_string(day);
        operation.commandId = "day-" + number;
        operation.cashBefore = cash;
        operation.cashAfter = cash;
        return operation;
    }

    void AddTrade(OperationType type, std::int64_t day, Product& product, std::int64_t& cash)
    {
        auto operation = Event(type, day, cash);
        const bool supply = type == OperationType::Supply;
        operation.source = supply ? "automation" : "simulation";
        operation.productId = product.id;
        operation.productName = product.name;
        operation.hasProductLine = true;
        operation.quantity = supply ? 10 : 1;
        operation.price = supply ? product.purchasePrice : product.retailPrice;
        operation.total = operation.quantity * operation.price;
        operation.stockBefore = product.stock;
        operation.cashDelta = supply ? -operation.total : operation.total;
        cash += operation.cashDelta;
        product.stock += supply ? operation.quantity : -operation.quantity;
        operation.cashAfter = cash;
        operation.stockAfter = product.stock;
        journal.push_back(operation);
    }

    void PrepareJournal()
    {
        auto opening = Event(OperationType::Opening, 1, 0);
        opening.total = 1000000;
        opening.cashAfter = 1000000;
        opening.cashDelta = 1000000;
        journal.push_back(opening);

        std::int64_t cash = 1000000;
        auto products = replay.state.products;
        for (std::int64_t day = 1; day <= 100; ++day) {
            for (auto& product : products) AddTrade(OperationType::Supply, day, product, cash);
            for (auto& product : products) {
                for (int sale = 0; sale < 10; ++sale) AddTrade(OperationType::Sale, day, product, cash);
            }
            auto rent = Event(OperationType::RentAccrued, day, cash);
            rent.total = 5000;
            rent.cashDelta = -5000;
            cash -= 5000;
            rent.cashAfter = cash;
            journal.push_back(rent);
            const auto closed = Event(OperationType::DayClosed, day, cash);
            journal.push_back(closed);
            auto networkClosed = Event(OperationType::NetworkDayClosed, day, cash);
            networkClosed.nextDay = day + 1;
            journal.push_back(networkClosed);
        }
    }
protected:
    void SetUp() override
    {
        replay.state.pointName = "Ларёк № 1";
        replay.state.revision = 1;
        replay.state.products = {
            {"bread", "Хлеб", 2000, 3500, 0},
            {"milk", "Молоко", 4000, 6500, 0},
            {"water", "Вода", 1500, 2500, 0}
        };
        for (const auto& product : replay.state.products) {
            AutomationRule rule;
            rule.productId = product.id;
            replay.state.rules.push_back(rule);
        }
        PointState point;
        point.name = replay.state.pointName;
        point.products = replay.state.products;
        point.rules = replay.state.rules;
        replay.state.points.push_back(point);
        PrepareJournal();
    }

    void ReplayJournal(const std::vector<Operation>& operations)
    {
        for (const auto& operation : operations) Ledger::Replay(replay, operation);
    }

    std::vector<std::int64_t> Stocks() const
    {
        std::vector<std::int64_t> stocks;
        for (const auto& product : replay.state.products) stocks.push_back(product.stock);
        return stocks;
    }
};

// После ста дней поставок и продаж остатки всех трёх товаров равны нулю.
TEST_F(LedgerTest, HundredDaysRestoreStocks)
{
    // Подготовка
    const auto& operations = journal;
    // Выполнение
    ReplayJournal(operations);
    // Проверка
    const auto stocks = Stocks();
    EXPECT_EQ(expectedStocks, stocks);
}

// Журнал восстанавливает кассу 5 500 000 копеек.
TEST_F(LedgerTest, HundredDaysRestoreCash)
{
    // Подготовка
    const auto& operations = journal;
    // Выполнение
    ReplayJournal(operations);
    // Проверка
    EXPECT_EQ(5500000, replay.state.cash);
}

// Журнал восстанавливает выручку 12 500 000 копеек.
TEST_F(LedgerTest, HundredDaysRestoreRevenue)
{
    // Подготовка
    const auto& operations = journal;
    // Выполнение
    ReplayJournal(operations);
    // Проверка
    EXPECT_EQ(12500000, replay.state.revenue);
}

// После ста закрытых дней текущим становится день 101.
TEST_F(LedgerTest, HundredDaysRestoreCurrentDay)
{
    // Подготовка
    const auto& operations = journal;
    // Выполнение
    ReplayJournal(operations);
    // Проверка
    EXPECT_EQ(101, replay.state.day);
}

// Все записи согласованного журнала восстанавливаются без расхождений.
TEST_F(LedgerTest, HundredDaysReplayWithoutDiscrepancies)
{
    // Подготовка
    const auto& operations = journal;
    // Выполнение
    ReplayJournal(operations);
    // Проверка
    const auto count = replay.discrepancies.size();
    EXPECT_EQ(0u, count);
}
}
