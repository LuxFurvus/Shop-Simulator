#include "JournalReplay.h"
#include <limits>
#include <stdexcept>

namespace shop {
void JournalReplay::Check(ReplayState& replay, const Operation& operation, const std::string& indicator, const std::string& message, std::int64_t expected, std::int64_t actual)
{
    if (expected == actual) return;
    Discrepancy difference;
    difference.indicator = indicator;
    difference.message = message;
    difference.operationId = operation.id;
    difference.productId = operation.productId;
    difference.expected = expected;
    difference.actual = actual;
    replay.discrepancies.push_back(difference);
}

void JournalReplay::Require(ReplayState& replay, const Operation& operation, bool condition, const std::string& indicator, const std::string& message)
{
    if (condition) return;
    Discrepancy difference;
    difference.indicator = indicator;
    difference.message = message;
    difference.hasValues = false;
    difference.operationId = operation.id;
    difference.productId = operation.productId;
    difference.expected = 1;
    replay.discrepancies.push_back(difference);
}

std::int64_t JournalReplay::Add(std::int64_t left, std::int64_t right)
{
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    if ((right > 0 && left > maximum - right) || (right < 0 && left < minimum - right)) {
        throw std::overflow_error("Переполнение при восстановлении операции. Дальнейшие итоги не проверены.");
    }
    return left + right;
}

void JournalReplay::Trade(ReplayState& replay, const Operation& operation, Product& product)
{
    auto& state = replay.state;
    Check(replay, operation, "stock_before", "Остаток до операции не совпадает с журналом.", product.stock, operation.stockBefore);
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const bool valid = operation.quantity > 0 && operation.quantity <= 2147483647 && operation.price > 0;
    Require(replay, operation, valid, "trade_arithmetic", "Количество должно быть от 1 до 2 147 483 647, цена — положительной.");
    if (operation.quantity <= 0 || operation.price <= 0) {
        replay.complete = false;
        return;
    }
    if (operation.quantity > maximum / operation.price) {
        throw std::overflow_error("Произведение цены и количества превышает допустимый диапазон.");
    }
    const auto total = operation.quantity * operation.price;
    const bool supply = operation.type == OperationType::Supply;
    const auto price = supply ? product.purchasePrice : product.retailPrice;
    Check(replay, operation, "historical_price", "Историческая цена не соответствует состоянию товара перед операцией.", price, operation.price);
    if (operation.type == OperationType::Unfulfilled) {
        Require(replay, operation, operation.quantity > product.stock, "unfulfilled_stock", "Отказ покупателю допустим только при недостаточном остатке.");
        Check(replay, operation, "total", "Отказ покупателю не должен иметь финансовой суммы.", 0, operation.total);
        const bool explained = !operation.reason.empty();
        Require(replay, operation, explained, "missing_reason", "У отказа покупателю должна быть причина.");
    } else {
        Check(replay, operation, "total", "Сумма не равна количеству, умноженному на историческую цену.", total, operation.total);
        if (supply) {
            Require(replay, operation, total <= state.cash, "supply_cash", "До поставки в кассе не хватало денег для её оплаты.");
            std::int64_t used = 0;
            for (const auto& item : state.products) used = Add(used, item.stock);
            const auto available = Add(state.capacity, -used);
            Require(replay, operation, operation.quantity <= available, "supply_capacity", "До поставки на складе не хватало места.");
        } else {
            Require(replay, operation, operation.quantity <= product.stock, "sale_stock", "До продажи не хватало товара.");
        }
        const auto cashDelta = supply ? -total : total;
        const auto stockDelta = supply ? operation.quantity : -operation.quantity;
        state.cash = Add(state.cash, cashDelta);
        product.stock = Add(product.stock, stockDelta);
        if (!supply) state.revenue = Add(state.revenue, total);
    }
    Check(replay, operation, "stock_after", "Остаток после операции не соответствует её содержимому.", product.stock, operation.stockAfter);
}

void JournalReplay::Event(ReplayState& replay, const Operation& operation, Product* product)
{
    auto& state = replay.state;
    if (operation.type == OperationType::Opening) {
        Require(replay, operation, !replay.openingSeen && replay.lastId == 0, "duplicate_opening", "Начальный капитал должен быть первой и единственной записью открытия.");
        Check(replay, operation, "opening_capital", "Неверный начальный капитал.", 1000000, operation.total);
        state.cash = Add(state.cash, operation.total);
        replay.openingSeen = true;
    } else if (operation.type == OperationType::Withdrawal) {
        Require(replay, operation, operation.total > 0, "withdrawal_amount", "Сумма изъятия должна быть строго положительной.");
        Require(replay, operation, operation.total <= state.cash, "withdrawal_cash", "Сумма изъятия превышает кассу до операции.");
        state.cash = Add(state.cash, -operation.total);
        state.wallet = Add(state.wallet, operation.total);
    } else if (operation.type == OperationType::PriceChange && product != nullptr) {
        Check(replay, operation, "price_before", "Старая розничная цена не соответствует журналу.", product->retailPrice, operation.priceBefore);
        Require(replay, operation, operation.priceAfter >= product->purchasePrice, "price_floor", "Новая цена ниже закупочной.");
        Require(replay, operation, operation.priceAfter != product->retailPrice, "price_unchanged", "Запись изменения цены должна действительно менять цену.");
        product->retailPrice = operation.priceAfter;
    } else if (operation.type == OperationType::RentAccrued) {
        Check(replay, operation, "rent_amount", "Аренда ларька должна составлять 50 рублей за день.", 5000, operation.total);
        Require(replay, operation, !replay.rentAccrued, "duplicate_rent", "Аренда уже начислена за этот день.");
        if (operation.modelVersion == 2) replay.legacyDebt = Add(replay.legacyDebt, 5000);
        else state.cash = Add(state.cash, -5000);
        replay.rentAccrued = true;
        replay.closingCommandId = operation.commandId;
    } else if (operation.type == OperationType::DebtPayment && operation.modelVersion == 2) {
        const auto payment = state.cash < replay.legacyDebt ? state.cash : replay.legacyDebt;
        Require(replay, operation, operation.total > 0, "payment_amount", "Оплата долга должна быть строго положительной.");
        Check(replay, operation, "payment", "Оплата должна покрывать максимально доступную часть долга.", payment, operation.total);
        Require(replay, operation, replay.rentAccrued && !replay.debtPaid, "payment_order", "Оплата должна следовать за начислением аренды и выполняться один раз.");
        state.cash = Add(state.cash, -payment);
        replay.legacyDebt = Add(replay.legacyDebt, -payment);
        replay.debtPaid = true;
    } else if (operation.type == OperationType::DayClosed) {
        Require(replay, operation, replay.rentAccrued, "missing_rent", "День закрыт без начисления аренды.");
        const auto remaining = operation.modelVersion == 2 ? (state.cash < replay.legacyDebt ? state.cash : replay.legacyDebt) : 0;
        Check(replay, operation, "missing_payment", "При закрытии дня осталась доступная, но неоплаченная часть долга.", 0, remaining);
        state.day = Add(state.day, 1);
        state.completedDays = Add(state.completedDays, 1);
        replay.rentAccrued = false;
        replay.debtPaid = false;
        replay.closingCommandId.clear();
    }
}

void JournalReplay::ApplyCurrent(ReplayState& replay, const Operation& operation)
{
    auto& state = replay.state;
    Check(replay, operation, "day", "День операции не соответствует последовательности журнала.", state.day, operation.day);
    Check(replay, operation, "point", "Операция относится к другой точке.", state.pointId, operation.pointId);
    Require(replay, operation, operation.id > replay.lastId, "order", "Нарушен порядок идентификаторов операций.");
    const auto type = static_cast<int>(operation.type);
    Require(replay, operation, type >= 0 && type <= 8, "operation_type", "Неизвестный тип операции.");
    const bool paymentAllowed = operation.modelVersion == 2 || operation.type != OperationType::DebtPayment;
    Require(replay, operation, paymentAllowed, "payment_removed", "В новой денежной модели отдельная оплата долга недопустима.");
    const bool trade = operation.type == OperationType::Supply || operation.type == OperationType::Sale || operation.type == OperationType::Unfulfilled;
    const bool price = operation.type == OperationType::PriceChange;
    Require(replay, operation, operation.hasProductLine == trade, "product_line", "Наличие товарной строки не соответствует типу операции.");
    Require(replay, operation, operation.hasPriceChange == price, "price_details", "Наличие записи изменения цены не соответствует типу операции.");
    const bool manual = trade || price || operation.type == OperationType::Withdrawal;
    const std::string source = manual ? "manual" : "system";
    Require(replay, operation, operation.source == source, "source", "Источник действия не соответствует типу операции.");
    if (type >= 4 || (operation.modelVersion == 3 && operation.type != OperationType::Opening)) {
        const bool hasCommand = !operation.commandId.empty();
        Require(replay, operation, hasCommand, "missing_command", "У новой операции отсутствует идентификатор команды.");
    }
    if (operation.type != OperationType::Opening) Require(replay, operation, replay.openingSeen, "missing_opening", "В журнале отсутствует начальный капитал перед действиями.");
    if (replay.rentAccrued) {
        const bool next = operation.type == OperationType::DebtPayment || operation.type == OperationType::DayClosed;
        Require(replay, operation, next, "closing_order", "Нарушен порядок начисления, оплаты и закрытия дня.");
        Require(replay, operation, operation.commandId == replay.closingCommandId, "closing_command", "Записи закрытия дня должны относиться к одной команде.");
    }
    Check(replay, operation, "cash_before", "Касса до операции не соответствует журналу.", state.cash, operation.cashBefore);
    const auto debt = operation.modelVersion == 2 ? replay.legacyDebt : 0;
    Check(replay, operation, "debt_before", "Исторический долг до операции не соответствует журналу.", debt, operation.debtBefore);
    Check(replay, operation, "wallet_before", "Кошелёк до операции не соответствует журналу.", state.wallet, operation.walletBefore);
    Product* product = nullptr;
    for (auto& candidate : state.products) {
        if (candidate.id == operation.productId) product = &candidate;
    }
    if (trade || price) Require(replay, operation, product != nullptr, "product", "Указан неизвестный товар.");
    if (price) Require(replay, operation, operation.priceProductId == operation.productId, "price_product", "Товар в записи изменения цены не совпадает с операцией.");
    if (!trade && !price) {
        const bool noProduct = operation.productId.empty();
        Require(replay, operation, noProduct, "unexpected_product", "У операции без товара обнаружены товарные данные.");
    }
    if (operation.total < 0) {
        Require(replay, operation, false, "negative_total", "Размер операции не может быть отрицательным.");
        replay.complete = false;
        return;
    }
    if (trade && product != nullptr) Trade(replay, operation, *product);
    else Event(replay, operation, product);
    if (!replay.complete) return;
    if (price || operation.type == OperationType::DayClosed) Check(replay, operation, "total", "Это событие не должно иметь финансовой суммы.", 0, operation.total);
    if (trade || price || operation.type == OperationType::Withdrawal || operation.type == OperationType::DayClosed) state.revision = Add(state.revision, 1);
    Check(replay, operation, "cash_after", "Касса после операции не соответствует её содержимому.", state.cash, operation.cashAfter);
    Check(replay, operation, "debt_after", "Исторический долг после операции не соответствует её содержимому.", operation.modelVersion == 2 ? replay.legacyDebt : 0, operation.debtAfter);
    Check(replay, operation, "wallet_after", "Кошелёк после операции не соответствует её содержимому.", state.wallet, operation.walletAfter);
    const bool nonnegative = (operation.modelVersion == 3 || state.cash >= 0) && replay.legacyDebt >= 0 && state.wallet >= 0;
    Require(replay, operation, nonnegative, "nonnegative_balances", "Кошелёк или исторический баланс вышел за допустимые пределы.");
    if (!nonnegative) replay.complete = false;
    std::int64_t used = 0;
    for (const auto& item : state.products) {
        used = Add(used, item.stock);
        const bool valid = item.stock >= 0 && item.stock <= state.capacity;
        Require(replay, operation, valid, "stock_bounds", "Остаток товара выходит за допустимые пределы.");
        if (item.stock < 0) replay.complete = false;
    }
    Require(replay, operation, used <= state.capacity, "capacity", "Превышена общая вместимость склада.");
    replay.lastId = operation.id;
}
}

namespace shop {
void JournalReplay::Apply(ReplayState& replay, const Operation& operation)
{
    const bool validVersion = operation.modelVersion == 2 || operation.modelVersion == 3;
    const bool forward = replay.modelVersion <= operation.modelVersion;
    const bool sameClosingModel = !replay.rentAccrued || replay.modelVersion == operation.modelVersion;
    if (!validVersion || !forward || !sameClosingModel) {
        Require(replay, operation, false, "model_version", "Нарушена последовательность версий денежной модели.");
        replay.complete = false;
        return;
    }
    replay.modelVersion = operation.modelVersion;
    if (operation.modelVersion == 2) {
        // Legacy rules use the original available cash only inside this adapter.
        replay.state.cash = Add(replay.state.cash, replay.legacyDebt);
        ApplyCurrent(replay, operation);
        replay.state.cash = Add(replay.state.cash, -replay.legacyDebt);
    } else {
        replay.legacyDebt = 0;
        ApplyCurrent(replay, operation);
    }
}
}
