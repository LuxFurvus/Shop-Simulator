#include <shop/Simulation.h>
#include <random>
#include <sstream>
#include <locale>
#include <stdexcept>
#include <utility>
#include <cmath>

namespace shop {
class CustomerRandom {
private:
    std::mt19937_64 engine_;
private:
    std::uint64_t Index(std::uint64_t bound);
public:
    explicit CustomerRandom(const RandomState& state);
    void Shuffle(std::vector<std::string>& products);
    std::string Choose(const std::vector<DemandWeight>& weights);
    RandomState Save() const;
    static RandomState Create();
};

CustomerRandom::CustomerRandom(const RandomState& state)
{
    if (state.algorithm != "mt19937_64-fisher-yates-v1" && state.algorithm != "mt19937_64-demand-v2") {
        throw std::runtime_error("Версия генератора покупателей не поддерживается.");
    }
    std::istringstream input(state.engine);
    const auto locale = std::locale::classic();
    input.imbue(locale);
    input >> engine_;
    if (!input) throw std::runtime_error("Состояние генератора покупателей повреждено.");
    input >> std::ws;
    const bool ended = input.eof();
    if (!ended) throw std::runtime_error("В состоянии генератора обнаружены лишние данные.");
}

std::uint64_t CustomerRandom::Index(std::uint64_t bound)
{
    const auto threshold = (std::uint64_t{0} - bound) % bound;
    while (true) {
        const auto value = engine_();
        if (value >= threshold) return value % bound;
    }
}

void CustomerRandom::Shuffle(std::vector<std::string>& products)
{
    auto remaining = products.size();
    while (remaining > 1) {
        const auto index = Index(remaining);
        --remaining;
        std::swap(products[remaining], products[index]);
    }
}

std::string CustomerRandom::Choose(const std::vector<DemandWeight>& weights)
{
    const auto value = engine_();
    const auto bits = value >> 11;
    const double sample = static_cast<double>(bits) / 9007199254740992.0;
    double cumulative = 0.0;
    for (const auto& weight : weights) {
        cumulative += weight.probability;
        if (sample < cumulative) return weight.productId;
    }
    const auto& last = weights.back();
    return last.productId;
}

RandomState CustomerRandom::Save() const
{
    std::ostringstream output;
    const auto locale = std::locale::classic();
    output.imbue(locale);
    output << engine_;
    RandomState state;
    state.algorithm = "mt19937_64-demand-v2";
    state.engine = output.str();
    return state;
}

RandomState CustomerRandom::Create()
{
    std::random_device source;
    const std::uint64_t high = source();
    const std::uint64_t low = source();
    const auto seed = (high << 32) ^ low;
    std::mt19937_64 engine(seed);
    std::ostringstream output;
    const auto locale = std::locale::classic();
    output.imbue(locale);
    output << engine;
    RandomState state;
    state.algorithm = "mt19937_64-demand-v2";
    state.engine = output.str();
    return state;
}

RandomState Simulation::InitialRandom() { return CustomerRandom::Create(); }

CustomerBatch Simulation::Customers(const std::vector<Product>& products, const RandomState& random)
{
    CustomerBatch result;
    for (const auto& product : products) {
        for (int index = 0; index < 10; ++index) result.products.push_back(product.id);
    }
    CustomerRandom generator(random);
    generator.Shuffle(result.products);
    result.random = generator.Save();
    return result;
}

CustomerBatch Simulation::Customers(const std::vector<Product>& products, const RandomState& random, bool adaptive, const std::vector<DemandWeight>& weights)
{
    if (!adaptive) return Customers(products, random);
    const auto count = products.size();
    const auto weightCount = weights.size();
    if (count == 0 || count != weightCount) throw std::invalid_argument("Веса спроса не соответствуют ассортименту.");
    double total = 0.0;
    for (std::size_t index = 0; index < count; ++index) {
        const auto& weight = weights[index];
        const bool finite = std::isfinite(weight.probability);
        if (weight.productId != products[index].id || !finite || weight.probability <= 0.0 || weight.probability > 1.0) throw std::invalid_argument("Некорректные вероятности спроса.");
        total += weight.probability;
    }
    const double difference = std::abs(total - 1.0);
    if (difference > 0.000000000001) throw std::invalid_argument("Сумма вероятностей спроса не равна единице.");
    CustomerRandom generator(random);
    CustomerBatch result;
    for (std::size_t index = 0; index < count * 10; ++index) {
        const auto product = generator.Choose(weights);
        result.products.push_back(product);
    }
    result.random = generator.Save();
    return result;
}
}
