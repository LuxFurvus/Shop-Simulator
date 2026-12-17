#include "JournalReplay.h"
#include <limits>
#include <stdexcept>
#include <shop/StateModel.h>
#include <shop/Catalog.h>
#include <shop/Development.h>

namespace shop {
void JournalReplay::Check(ReplayState& replay, const Operation& operation, const std::string& indicator, const std::string& message, std::int64_t expected, std::int64_t actual)
{
    if (expected == actual) return;
    Discrepancy difference;
    difference.indicator = indicator;
    difference.message = message;
    difference.operationId = operation.id;
    difference.pointId = operation.pointId;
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
    difference.pointId = operation.pointId;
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
    const bool rejectedSupply = operation.type == OperationType::AutoSupplyRejected;
    const bool supply = operation.type == OperationType::Supply || rejectedSupply;
    const auto price = supply ? product.purchasePrice : product.retailPrice;
    Check(replay, operation, "historical_price", "Историческая цена не соответствует состоянию товара перед операцией.", price, operation.price);
    if (rejectedSupply) {
        std::int64_t used = 0;
        for (const auto& item : state.products) used = Add(used, item.stock);
        const auto available = Add(state.capacity, -used);
        Require(replay, operation, total > state.cash || operation.quantity > available, "automation_rejection", "Автозаказ отклонён без нехватки денег или места.");
        Check(replay, operation, "total", "Отказ автозакупки не должен иметь финансовой суммы.", 0, operation.total);
        const bool explained = !operation.reason.empty();
        Require(replay, operation, explained, "missing_reason", "У отказа автозакупки должна быть причина.");
    } else if (operation.type == OperationType::Unfulfilled) {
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

void JournalReplay::Rule(ReplayState& replay, const Operation& operation)
{
    Check(replay, operation, "total", "Изменение правила не должно иметь финансовой суммы.", 0, operation.total);
    for (auto& rule : replay.state.rules) {
        if (rule.productId != operation.productId) continue;
        const auto& before = operation.ruleBefore;
        const auto& after = operation.ruleAfter;
        Require(replay, operation, rule.enabled == before.enabled && rule.threshold == before.threshold && rule.target == before.target, "rule_before", "Предыдущее правило не соответствует журналу.");
        const bool valid = after.pointId == replay.state.pointId && after.productId == rule.productId && after.threshold >= 0 && after.target >= after.threshold && after.target <= replay.state.capacity && (!after.enabled || after.threshold >= 1);
        Require(replay, operation, valid, "rule_values", "Новое правило имеет недопустимые параметры.");
        const bool changed = before.enabled != after.enabled || before.threshold != after.threshold || before.target != after.target;
        Require(replay, operation, changed, "rule_unchanged", "Запись изменения правила должна менять его значения.");
        rule = after;
        return;
    }
    Require(replay, operation, false, "rule_product", "В журнале указан товар без правила.");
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
        Check(replay, operation, "rent_amount", "Аренда должна соответствовать параметрам точки.", state.rent, operation.total);
        Require(replay, operation, !replay.rentAccrued, "duplicate_rent", "Аренда уже начислена за этот день.");
        if (operation.modelVersion == 2) replay.legacyDebt = Add(replay.legacyDebt, state.rent);
        else state.cash = Add(state.cash, -state.rent);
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
        if (operation.modelVersion < 5) {
            state.day = Add(state.day, 1);
            state.completedDays = Add(state.completedDays, 1);
        } else {
            for (const auto point : replay.closedPoints) {
                Require(replay, operation, point != operation.pointId, "duplicate_day", "Точка уже завершила этот день.");
            }
            replay.closedPoints.push_back(operation.pointId);
            if (replay.dayCommandId.empty()) replay.dayCommandId = operation.commandId;
            Require(replay, operation, replay.dayCommandId == operation.commandId, "day_command", "Точки должны завершаться одним общим расчётом.");
        }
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
    const auto lastType = operation.modelVersion >= 4 ? 10 : 8;
    Require(replay, operation, type >= 0 && type <= lastType, "operation_type", "Неизвестный тип операции.");
    const bool paymentAllowed = operation.modelVersion == 2 || operation.type != OperationType::DebtPayment;
    Require(replay, operation, paymentAllowed, "payment_removed", "В новой денежной модели отдельная оплата долга недопустима.");
    const bool trade = operation.type == OperationType::Supply || operation.type == OperationType::Sale || operation.type == OperationType::Unfulfilled || operation.type == OperationType::AutoSupplyRejected;
    const bool price = operation.type == OperationType::PriceChange;
    const bool rule = operation.type == OperationType::AutomationRuleChanged;
    Require(replay, operation, operation.hasProductLine == trade, "product_line", "Наличие товарной строки не соответствует типу операции.");
    Require(replay, operation, operation.hasPriceChange == price, "price_details", "Наличие записи изменения цены не соответствует типу операции.");
    Require(replay, operation, operation.hasRuleChange == rule, "rule_details", "Наличие записи изменения правила не соответствует типу операции.");
    const bool manual = trade || price || operation.type == OperationType::Withdrawal || rule;
    const std::string source = manual ? "manual" : "system";
    bool validSource = operation.source == source;
    if (operation.modelVersion >= 4) {
        if (operation.type == OperationType::Supply) validSource = operation.source == "manual" || operation.source == "automation";
        if (operation.type == OperationType::Sale || operation.type == OperationType::Unfulfilled) validSource = operation.source == "manual" || operation.source == "simulation";
        if (operation.type == OperationType::AutoSupplyRejected) validSource = operation.source == "automation";
    }
    Require(replay, operation, validSource, "source", "Источник действия не соответствует типу операции.");
    if (type >= 4 || (operation.modelVersion >= 3 && operation.type != OperationType::Opening)) {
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
    if (trade || price || rule) Require(replay, operation, product != nullptr, "product", "Указан неизвестный товар.");
    if (price) Require(replay, operation, operation.priceProductId == operation.productId, "price_product", "Товар в записи изменения цены не совпадает с операцией.");
    if (!trade && !price && !rule) {
        const bool noProduct = operation.productId.empty();
        Require(replay, operation, noProduct, "unexpected_product", "У операции без товара обнаружены товарные данные.");
    }
    if (operation.total < 0) {
        Require(replay, operation, false, "negative_total", "Размер операции не может быть отрицательным.");
        replay.complete = false;
        return;
    }
    if (rule && product != nullptr) Rule(replay, operation);
    else if (trade && product != nullptr) Trade(replay, operation, *product);
    else Event(replay, operation, product);
    if (!replay.complete) return;
    if (price || operation.type == OperationType::DayClosed) Check(replay, operation, "total", "Это событие не должно иметь финансовой суммы.", 0, operation.total);
    if (trade || price || rule || operation.type == OperationType::Withdrawal || operation.type == OperationType::DayClosed) state.revision = Add(state.revision, 1);
    Check(replay, operation, "cash_after", "Касса после операции не соответствует её содержимому.", state.cash, operation.cashAfter);
    Check(replay, operation, "debt_after", "Исторический долг после операции не соответствует её содержимому.", operation.modelVersion == 2 ? replay.legacyDebt : 0, operation.debtAfter);
    Check(replay, operation, "wallet_after", "Кошелёк после операции не соответствует её содержимому.", state.wallet, operation.walletAfter);
    const bool nonnegative = (operation.modelVersion >= 3 || state.cash >= 0) && replay.legacyDebt >= 0 && state.wallet >= 0;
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
    const bool validVersion = operation.modelVersion == 2 || operation.modelVersion == 3 || operation.modelVersion == 4 || operation.modelVersion == 5;
    const bool forward = replay.modelVersion <= operation.modelVersion;
    const bool sameClosingModel = !replay.rentAccrued || replay.modelVersion == operation.modelVersion;
    if (!validVersion || !forward || !sameClosingModel) {
        Require(replay, operation, false, "model_version", "Нарушена последовательность версий денежной модели.");
        replay.complete = false;
        return;
    }
    replay.modelVersion = operation.modelVersion;
    if (operation.modelVersion == 5) {
        const auto type = static_cast<int>(operation.type);
        if (type >= 11) {
            ApplyNetwork(replay, operation);
            return;
        }
        const bool noTransfer = replay.pendingTransfers.empty();
        Require(replay, operation, noTransfer && replay.openingStep == 0, "unfinished_action", "Предыдущее открытие или перевод не завершены.");
        const bool closing = !replay.closedPoints.empty();
        const bool closingType = operation.type == OperationType::RentAccrued || operation.type == OperationType::DayClosed;
        Require(replay, operation, !closing || closingType, "closing_order", "После закрытия первой точки допускается только завершение остальных точек.");
        StateModel::Select(replay.state, operation.pointId);
        for (const auto point : replay.closedPoints) {
            Require(replay, operation, point != operation.pointId, "closed_point", "После закрытия точки обнаружено действие в том же дне.");
        }
    }
    if (operation.modelVersion == 2) {
        // Legacy rules use the original available cash only inside this adapter.
        replay.state.cash = Add(replay.state.cash, replay.legacyDebt);
        ApplyCurrent(replay, operation);
        replay.state.cash = Add(replay.state.cash, -replay.legacyDebt);
    } else {
        replay.legacyDebt = 0;
        ApplyCurrent(replay, operation);
    }
    StateModel::Store(replay.state);
}
}

namespace shop {
void JournalReplay::ApplyNetwork(ReplayState& replay, const Operation& operation)
{
    auto& state = replay.state;
    const auto type = operation.type;
    Require(replay, operation, operation.id > replay.lastId, "order", "Нарушен порядок операций.");
    Check(replay, operation, "day", "Неверный общий день операции.", state.day, operation.day);
    const bool command = !operation.commandId.empty();
    Require(replay, operation, command, "missing_command", "Отсутствует идентификатор команды.");
    const bool system = type == OperationType::NetworkDayClosed;
    const bool closing = !replay.closedPoints.empty();
    Require(replay, operation, !closing || system, "closing_order", "Расширение или перевод внутри закрытия дня недопустимы.");
    const std::string source = system ? "system" : "manual";
    Require(replay, operation, operation.source == source, "source", "Неверный источник события сети.");
    Require(replay, operation, !replay.rentAccrued && !operation.hasProductLine && !operation.hasPriceChange && !operation.hasRuleChange, "network_shape", "Нарушена структура события сети.");
    Require(replay, operation, replay.openingSeen, "missing_opening", "Отсутствует начальный капитал.");
    const bool pending = !replay.pendingTransfers.empty();
    Require(replay, operation, !pending || type == OperationType::TransferIn, "transfer_pair", "Перевод должен содержать последовательные списание и зачисление.");
    if (replay.openingStep != 0) {
        Require(replay, operation, operation.commandId == replay.openingCommandId, "opening_command", "Открытие точки должно проводиться одной командой.");
        const bool expected = (replay.openingStep == 1 && type == OperationType::PointOpened) ||
            (replay.openingStep == 2 && type == OperationType::TransferOut) ||
            (replay.openingStep == 3 && type == OperationType::TransferIn) ||
            (replay.openingStep == 4 && type == OperationType::NetworkStageChanged);
        Require(replay, operation, expected, "opening_order", "Нарушен порядок событий открытия точки.");
    }
    if (type == OperationType::PointOpened) {
        const auto& last = state.points.back();
        const auto nextId = Add(last.id, 1);
        Check(replay, operation, "point", "Неверный идентификатор новой точки.", nextId, operation.pointId);
        Require(replay, operation, replay.openingStep == 1 && replay.openingSource == operation.relatedPointId && nextId <= 3, "point_opening", "Точка создана без оплаты открытия.");
        PointState point;
        point.id = operation.pointId;
        const auto number = std::to_string(point.id);
        point.name = "Магазин № " + number;
        point.openedDay = state.day;
        point.capacity = 400;
        point.rent = 15000;
        state.points.push_back(point);
        StateModel::Select(state, point.id);
        const std::int64_t count = state.stage == DevelopmentStage::Network ? 10 : 6;
        Catalog::Expand(state, count);
        StateModel::Store(state);
        Check(replay, operation, "capacity_after", "Неверная вместимость новой точки.", 400, operation.capacityAfter);
        Check(replay, operation, "rent_after", "Неверная аренда новой точки.", 15000, operation.rentAfter);
        replay.openingStep = 2;
    } else StateModel::Select(state, operation.pointId);
    Check(replay, operation, "cash_before", "Неверная касса до события.", state.cash, operation.cashBefore);
    Check(replay, operation, "wallet_before", "Неверный кошелёк до события.", state.wallet, operation.walletBefore);
    Check(replay, operation, "debt_before", "Отдельный баланс долга не используется.", 0, operation.debtBefore);
    Check(replay, operation, "debt_after", "Отдельный баланс долга не используется.", 0, operation.debtAfter);
    if (type == OperationType::PointUpgraded || type == OperationType::ExpansionExpense) {
        const auto previews = Development::Preview(state, operation.pointId);
        const bool upgrade = type == OperationType::PointUpgraded;
        const auto& preview = previews[upgrade ? 0 : 1];
        Require(replay, operation, preview.available, "development_conditions", "Условия расширения не выполнены.");
        Check(replay, operation, "total", "Неверная стоимость расширения.", preview.cost, operation.total);
        state.cash = Add(state.cash, -preview.cost);
        if (upgrade) {
            Check(replay, operation, "capacity_before", "Неверная вместимость до улучшения.", state.capacity, operation.capacityBefore);
            Check(replay, operation, "rent_before", "Неверная аренда до улучшения.", state.rent, operation.rentBefore);
            Require(replay, operation, operation.stageBefore == state.stage && operation.stageAfter == DevelopmentStage::Store, "stage", "Неверный переход стадии.");
            state.capacity = 400;
            state.rent = 15000;
            state.pointName = "Магазин № 1";
            state.stage = DevelopmentStage::Store;
            Catalog::Expand(state, 6);
            Check(replay, operation, "capacity_after", "Неверная вместимость после улучшения.", state.capacity, operation.capacityAfter);
            Check(replay, operation, "rent_after", "Неверная аренда после улучшения.", state.rent, operation.rentAfter);
        } else {
            replay.openingSource = operation.pointId;
            replay.openingCommandId = operation.commandId;
            replay.openingStep = 1;
        }
    } else if (type == OperationType::TransferOut) {
        Require(replay, operation, operation.total > 0 && operation.total <= state.cash && operation.pointId != operation.relatedPointId, "transfer_amount", "Недопустимая сумма перевода.");
        const bool identity = !operation.transferId.empty();
        Require(replay, operation, identity && operation.transferId == operation.commandId, "transfer_id", "У перевода отсутствует общий идентификатор.");
        auto target = state;
        StateModel::Select(target, operation.relatedPointId);
        if (replay.openingStep == 2) {
            const auto& newest = state.points.back();
            Require(replay, operation, operation.pointId == replay.openingSource && operation.relatedPointId == newest.id && operation.total == 100000, "opening_transfer", "Новая точка должна получить 1 000 ₽ из источника открытия.");
            replay.openingStep = 3;
        }
        state.cash = Add(state.cash, -operation.total);
        replay.pendingTransfers.push_back(operation);
    } else if (type == OperationType::TransferIn) {
        const bool found = !replay.pendingTransfers.empty();
        Require(replay, operation, found, "transfer_pair", "Зачисление без списания.");
        if (found) {
            const auto& debit = replay.pendingTransfers.back();
            const bool pair = debit.pointId == operation.relatedPointId && debit.relatedPointId == operation.pointId && debit.total == operation.total && debit.transferId == operation.transferId && debit.commandId == operation.commandId;
            Require(replay, operation, pair, "transfer_pair", "Стороны перевода не совпадают.");
            replay.pendingTransfers.pop_back();
        }
        state.cash = Add(state.cash, operation.total);
        if (replay.openingStep == 3) replay.openingStep = state.stage == DevelopmentStage::Network ? 0 : 4;
    } else if (type == OperationType::NetworkStageChanged) {
        const auto count = state.points.size();
        Require(replay, operation, replay.openingStep == 4 && state.stage == DevelopmentStage::Store && count == 2 && operation.stageBefore == state.stage && operation.stageAfter == DevelopmentStage::Network, "network_stage", "Неверный переход к сети.");
        const auto points = state.points;
        for (const auto& point : points) {
            StateModel::Select(state, point.id);
            Catalog::Expand(state, 10);
            StateModel::Store(state);
        }
        state.stage = DevelopmentStage::Network;
        StateModel::Select(state, operation.pointId);
        replay.openingStep = 0;
    } else if (type == OperationType::NetworkDayClosed) {
        const auto count = state.points.size();
        const auto closed = replay.closedPoints.size();
        Require(replay, operation, count == closed && operation.commandId == replay.dayCommandId && operation.pointId == 1, "network_day", "Не все точки завершили общий день.");
        state.day = Add(state.day, 1);
        state.completedDays = Add(state.completedDays, 1);
        replay.closedPoints.clear();
        replay.dayCommandId.clear();
    } else Require(replay, operation, type == OperationType::PointOpened, "operation_type", "Неизвестное событие сети.");
    if (type != OperationType::PointUpgraded && type != OperationType::ExpansionExpense && type != OperationType::TransferOut && type != OperationType::TransferIn) {
        Check(replay, operation, "total", "Событие не должно иметь финансовой суммы.", 0, operation.total);
    }
    Check(replay, operation, "cash_after", "Неверная касса после события.", state.cash, operation.cashAfter);
    Check(replay, operation, "wallet_after", "Неверный кошелёк после события.", state.wallet, operation.walletAfter);
    state.revision = Add(state.revision, 1);
    StateModel::Store(state);
    replay.lastId = operation.id;
}
}
