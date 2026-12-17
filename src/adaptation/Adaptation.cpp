#include <shop/Adaptation.h>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace shop {
void Adaptation::Validate(const DemandParameters& parameters)
{
    const bool averageValid = std::isfinite(parameters.average);
    const bool coefficientValid = std::isfinite(parameters.coefficient);
    if (!averageValid || !coefficientValid || parameters.average < 0.0 || parameters.coefficient < 0.5 || parameters.coefficient > 2.0 || parameters.suitableDays < 0 || parameters.lastDay < 0) {
        throw std::runtime_error("Некорректные параметры адаптации в сохранении.");
    }
}

std::vector<DemandWeight> Adaptation::Weights(const AdaptationSnapshot& snapshot)
{
    double total = 0.0;
    for (const auto& item : snapshot.items) {
        Validate(item.parameters);
        total += snapshot.enabled ? item.parameters.coefficient : 1.0;
    }
    const auto count = snapshot.items.size();
    std::vector<DemandWeight> weights;
    for (const auto& item : snapshot.items) {
        DemandWeight weight;
        weight.productId = item.productId;
        weight.weight = snapshot.enabled ? item.parameters.coefficient : 1.0;
        weight.probability = weight.weight / total;
        weight.expectedRequests = weight.probability * 10.0 * static_cast<double>(count);
        weights.push_back(weight);
    }
    return weights;
}

DemandDay Adaptation::Learn(const DemandDay& facts)
{
    Validate(facts.before);
    if (facts.before.lastDay >= facts.day) throw std::runtime_error("Этот день уже обработан адаптацией.");
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    if (facts.manualSales < 0 || facts.simulatedSales < 0 || facts.manualSales > maximum - facts.simulatedSales) throw std::overflow_error("Превышен предел количества продаж для обучения.");
    auto result = facts;
    result.sales = facts.manualSales + facts.simulatedSales;
    result.after = facts.before;
    result.after.lastDay = facts.day;
    result.suitable = false;
    if (!facts.enabled) result.reason = "Адаптация выключена";
    else if (facts.startingStock == 0) result.reason = "Нет товара после автозакупок";
    else if (facts.exhaustedOperationId != 0) result.reason = "Товар закончился при обслуживании покупателей";
    else {
        if (facts.before.suitableDays == maximum) throw std::overflow_error("Превышен счётчик подходящих дней.");
        result.suitable = true;
        result.reason = "Дефицита не было; день принят для обучения";
        result.after.average = 0.8 * facts.before.average + 0.2 * static_cast<double>(result.sales);
        ++result.after.suitableDays;
        if (result.after.suitableDays >= 3) {
            const double coefficient = result.after.average / 10.0;
            result.after.coefficient = coefficient < 0.5 ? 0.5 : (coefficient > 2.0 ? 2.0 : coefficient);
        }
    }
    Validate(result.after);
    return result;
}
}
