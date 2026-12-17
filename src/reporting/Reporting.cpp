#include <shop/Reporting.h>
#include <limits>
#include <stdexcept>
#include <shop/StateModel.h>

namespace shop {
std::int64_t Reporting::Add(std::int64_t left, std::int64_t right)
{
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    if ((right > 0 && left > maximum - right) || (right < 0 && left < minimum - right)) {
        throw std::runtime_error("Суммы отчёта превышают допустимый числовой предел.");
    }
    return left + right;
}

FinancialReport Reporting::Start(std::int64_t fromDay, std::int64_t toDay, const GameState& current, const GameState& initial)
{
    if (fromDay < 1 || toDay < fromDay || toDay > current.day) {
        throw std::invalid_argument("Выберите диапазон от первого до текущего игрового дня включительно.");
    }
    FinancialReport report;
    report.revision = current.revision;
    report.fromDay = fromDay;
    report.toDay = toDay;
    report.incomplete = toDay == current.day;
    report.beginning = initial;
    report.ending = initial;
    return report;
}

void Reporting::Accumulate(FinancialReport& report, const Operation& operation, const GameState& after)
{
    const auto scoped = StateModel::Scope(after, report.pointId);
    if (operation.type == OperationType::Opening || operation.day < report.fromDay) report.beginning = scoped;
    if (operation.day <= report.toDay) report.ending = scoped;
    if (operation.day < report.fromDay || operation.day > report.toDay) return;
    if (report.pointId != 0 && report.pointId != operation.pointId) return;
    switch (operation.type) {
    case OperationType::Sale: report.revenue = Add(report.revenue, operation.total); break;
    case OperationType::Supply: report.purchases = Add(report.purchases, operation.total); break;
    case OperationType::RentAccrued: report.rent = Add(report.rent, operation.total); break;
    case OperationType::Withdrawal: report.withdrawals = Add(report.withdrawals, operation.total); break;
    case OperationType::PointUpgraded:
    case OperationType::ExpansionExpense: report.expansion = Add(report.expansion, operation.total); break;
    case OperationType::TransferIn: report.incomingTransfers = Add(report.incomingTransfers, operation.total); break;
    case OperationType::TransferOut: report.outgoingTransfers = Add(report.outgoingTransfers, operation.total); break;
    default: break;
    }
}

void Reporting::Finish(FinancialReport& report)
{
    auto result = Add(report.revenue, -report.purchases);
    result = Add(result, -report.rent);
    report.result = Add(result, -report.expansion);
}

void Reporting::Compare(Reconciliation& result, const std::string& indicator, const std::string& productId, std::int64_t expected, std::int64_t actual)
{
    if (expected == actual) return;
    Discrepancy difference;
    difference.indicator = indicator;
    difference.message = "Сохранённое значение отличается от восстановленного по журналу.";
    difference.productId = productId;
    difference.expected = expected;
    difference.actual = actual;
    result.discrepancies.push_back(difference);
}

Reconciliation Reporting::ReconcilePoint(const ReplayState& replay, const GameState& current, std::int64_t operations)
{
    Reconciliation result;
    result.revision = current.revision;
    result.operations = operations;
    result.discrepancies = replay.discrepancies;
    result.complete = replay.complete;
    if (!result.complete) return result;
    const auto& expected = replay.state;
    Compare(result, "cash", "", expected.cash, current.cash);
    Compare(result, "revenue", "", expected.revenue, current.revenue);
    for (const auto& product : current.products) {
        for (const auto& restored : expected.products) {
            if (product.id != restored.id) continue;
            Compare(result, "stock", product.id, restored.stock, product.stock);
            Compare(result, "retail_price", product.id, restored.retailPrice, product.retailPrice);
            Compare(result, "purchase_price", product.id, restored.purchasePrice, product.purchasePrice);
        }
    }
    const auto currentRules = current.rules.size();
    const auto replayRules = expected.rules.size();
    const auto currentCount = static_cast<std::int64_t>(currentRules);
    const auto expectedCount = static_cast<std::int64_t>(replayRules);
    Compare(result, "rule_count", "", expectedCount, currentCount);
    for (const auto& rule : current.rules) {
        for (const auto& restored : expected.rules) {
            if (rule.productId != restored.productId) continue;
            const std::int64_t enabled = rule.enabled ? 1 : 0;
            const std::int64_t restoredEnabled = restored.enabled ? 1 : 0;
            Compare(result, "rule_enabled", rule.productId, restoredEnabled, enabled);
            Compare(result, "rule_threshold", rule.productId, restored.threshold, rule.threshold);
            Compare(result, "rule_target", rule.productId, restored.target, rule.target);
        }
    }
    result.matched = result.discrepancies.empty();
    return result;
}
}

namespace shop {
Reconciliation Reporting::Reconcile(const ReplayState& replay, const GameState& current, std::int64_t operations)
{
    Reconciliation result;
    result.complete = replay.complete;
    result.revision = current.revision;
    result.operations = operations;
    result.discrepancies = replay.discrepancies;
    if (!replay.complete) return result;
    Compare(result, "wallet", "", replay.state.wallet, current.wallet);
    Compare(result, "day", "", replay.state.day, current.day);
    Compare(result, "completed_days", "", replay.state.completedDays, current.completedDays);
    Compare(result, "revision", "", replay.state.revision, current.revision);
    const std::int64_t opening = replay.openingSeen ? 1 : 0;
    Compare(result, "opening", "", 1, opening);
    const std::int64_t unfinishedDay = replay.rentAccrued ? 1 : 0;
    Compare(result, "unfinished_day", "", 0, unfinishedDay);
    const auto expectedCount = replay.state.points.size();
    const auto actualCount = current.points.size();
    const auto expectedPoints = static_cast<std::int64_t>(expectedCount);
    const auto actualPoints = static_cast<std::int64_t>(actualCount);
    Compare(result, "point_count", "", expectedPoints, actualPoints);
    const auto expectedStage = static_cast<std::int64_t>(replay.state.stage);
    const auto actualStage = static_cast<std::int64_t>(current.stage);
    Compare(result, "stage", "", expectedStage, actualStage);
    const bool transfers = replay.pendingTransfers.empty();
    const bool days = replay.closedPoints.empty();
    const std::int64_t unfinished = !transfers || !days || replay.openingStep != 0 ? 1 : 0;
    Compare(result, "unfinished_action", "", 0, unfinished);
    for (const auto& point : current.points) {
        bool found = false;
        for (const auto& expected : replay.state.points) {
            if (point.id == expected.id) found = true;
        }
        if (!found) {
            Discrepancy difference;
            difference.pointId = point.id;
            difference.indicator = "missing_point";
            difference.message = "Точка отсутствует в журнале.";
            difference.hasValues = false;
            result.discrepancies.push_back(difference);
            continue;
        }
        auto selectedReplay = replay;
        selectedReplay.discrepancies.clear();
        StateModel::Select(selectedReplay.state, point.id);
        auto selectedCurrent = current;
        StateModel::Select(selectedCurrent, point.id);
        auto checked = ReconcilePoint(selectedReplay, selectedCurrent, operations);
        const auto& expected = selectedReplay.state;
        Compare(checked, "capacity", "", expected.capacity, point.capacity);
        Compare(checked, "rent", "", expected.rent, point.rent);
        Compare(checked, "opened_day", "", expected.openedDay, point.openedDay);
        const std::int64_t name = expected.pointName == point.name ? 1 : 0;
        Compare(checked, "point_name", "", 1, name);
        const auto expectedProducts = expected.products.size();
        const auto actualProducts = point.products.size();
        const auto expectedNumber = static_cast<std::int64_t>(expectedProducts);
        const auto actualNumber = static_cast<std::int64_t>(actualProducts);
        Compare(checked, "product_count", "", expectedNumber, actualNumber);
        for (const auto& product : point.products) {
            bool exists = false;
            for (const auto& restored : expected.products) {
                if (product.id == restored.id) exists = true;
            }
            const std::int64_t present = exists ? 1 : 0;
            Compare(checked, "product", product.id, 1, present);
        }
        for (auto difference : checked.discrepancies) {
            difference.pointId = point.id;
            result.discrepancies.push_back(difference);
        }
    }
    const bool empty = result.discrepancies.empty();
    result.matched = result.complete && empty;
    return result;
}
}
