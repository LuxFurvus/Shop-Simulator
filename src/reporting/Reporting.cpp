#include <shop/Reporting.h>
#include <limits>
#include <stdexcept>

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
    if (operation.type == OperationType::Opening || operation.day < report.fromDay) report.beginning = after;
    if (operation.day <= report.toDay) report.ending = after;
    if (operation.day < report.fromDay || operation.day > report.toDay) return;
    switch (operation.type) {
    case OperationType::Sale: report.revenue = Add(report.revenue, operation.total); break;
    case OperationType::Supply: report.purchases = Add(report.purchases, operation.total); break;
    case OperationType::RentAccrued: report.rent = Add(report.rent, operation.total); break;
    case OperationType::Withdrawal: report.withdrawals = Add(report.withdrawals, operation.total); break;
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

Reconciliation Reporting::Reconcile(const ReplayState& replay, const GameState& current, std::int64_t operations)
{
    Reconciliation result;
    result.revision = current.revision;
    result.operations = operations;
    result.discrepancies = replay.discrepancies;
    result.complete = replay.complete;
    if (!result.complete) return result;
    const auto& expected = replay.state;
    Compare(result, "cash", "", expected.cash, current.cash);
    Compare(result, "wallet", "", expected.wallet, current.wallet);
    Compare(result, "revenue", "", expected.revenue, current.revenue);
    Compare(result, "day", "", expected.day, current.day);
    Compare(result, "completed_days", "", expected.completedDays, current.completedDays);
    Compare(result, "revision", "", expected.revision, current.revision);
    const std::int64_t opening = replay.openingSeen ? 1 : 0;
    Compare(result, "opening", "", 1, opening);
    const std::int64_t unfinished = replay.rentAccrued ? 1 : 0;
    Compare(result, "unfinished_day", "", 0, unfinished);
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
