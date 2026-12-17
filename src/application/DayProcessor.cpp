#include "DayProcessor.h"
#include <shop/Automation.h>
#include <shop/Simulation.h>
#include <shop/TradeRules.h>
#include <shop/Ledger.h>
#include <limits>
#include <stdexcept>
#include <shop/StateModel.h>
#include <shop/Adaptation.h>

namespace shop {
void DayProcessor::Trade(IStorage& storage, GameState& state, const TradeCommand& command, const std::string& source)
{
    auto decision = TradeRules::Evaluate(state, command);
    if (!decision.accepted && decision.code != "insufficient_stock" && decision.code != "insufficient_cash" && decision.code != "capacity_exceeded") {
        throw std::runtime_error(decision.message);
    }
    auto operation = Ledger::FromDecision(state, command, decision);
    operation.source = source;
    operation.commandId = command.id;
    operation.walletBefore = state.wallet;
    operation.walletAfter = state.wallet;
    if (source == "automation" && !decision.accepted) {
        operation.type = OperationType::AutoSupplyRejected;
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        if (state.revision == maximum) throw std::overflow_error("Превышен счётчик изменений состояния.");
        ++decision.state.revision;
    }
    storage.Append(operation);
    state = decision.state;
}

SimulationJob DayProcessor::Run(IStorage& storage, const SimulationJob& job)
{
    storage.Begin();
    try {
        auto state = storage.LoadState();
        const auto expected = job.startDay + job.completedDays;
        if (state.day != expected) throw std::runtime_error("День задания не соответствует сохранению.");
        const auto day = state.day;
        const auto dayText = std::to_string(day);
        const auto commandId = job.id + "-day-" + dayText;
        const auto points = state.points;
        for (const auto& point : points) {
            StateModel::Select(state, point.id);
            const auto products = state.products;
            const auto rules = state.rules;
            for (const auto& product : products) {
                for (const auto& rule : rules) {
                    if (rule.productId != product.id) continue;
                    const auto order = Automation::Order(state, rule, commandId);
                    if (order) Trade(storage, state, *order, "automation");
                    break;
                }
            }
            StateModel::Store(state);
        }
        auto random = storage.LoadRandom();
        std::vector<DemandDay> learning;
        for (const auto& point : points) {
            StateModel::Select(state, point.id);
            const auto snapshot = storage.LoadAdaptation(point.id);
            const auto weights = Adaptation::Weights(snapshot);
            const auto startingProducts = state.products;
            const auto customers = Simulation::Customers(state.products, random, snapshot.enabled, weights);
            for (const auto& productId : customers.products) {
                TradeCommand command;
                command.id = commandId;
                command.pointId = point.id;
                command.type = CommandType::Sale;
                command.productId = productId;
                command.quantity = 1;
                Trade(storage, state, command, "simulation");
            }
            random = customers.random;
            auto facts = storage.DaySales(day, point.id);
            for (auto& fact : facts) {
                fact.enabled = snapshot.enabled;
                fact.algorithm = snapshot.enabled ? "mt19937_64-weighted53-v1" : "mt19937_64-fisher-yates-v1";
                for (const auto& product : startingProducts) {
                    if (product.id == fact.productId) fact.startingStock = product.stock;
                }
                for (const auto& item : snapshot.items) {
                    if (item.productId == fact.productId) fact.before = item.parameters;
                }
                for (const auto& weight : weights) {
                    if (weight.productId == fact.productId) fact.applied = weight;
                }
                learning.push_back(fact);
            }
            StateModel::Store(state);
        }
        for (const auto& point : points) {
            StateModel::Select(state, point.id);
            EndDayCommand close;
            close.id = commandId;
            close.expectedDay = day;
            auto decision = TradeRules::EndDay(state, close);
            if (!decision.accepted) throw std::runtime_error(decision.message);
            Command normalized;
            normalized.id = commandId;
            normalized.type = CommandType::EndDay;
            normalized.pointId = point.id;
            normalized.expectedDay = day;
            const auto operations = Ledger::FromAction(state, normalized, decision);
            for (const auto& operation : operations) storage.Append(operation);
            decision.state.day = day;
            decision.state.completedDays = state.completedDays;
            state = decision.state;
            StateModel::Store(state);
        }
        for (const auto& facts : learning) {
            const auto result = Adaptation::Learn(facts);
            storage.SaveAdaptationDay(result);
        }
        StateModel::Select(state, 1);
        Operation closed;
        closed.type = OperationType::NetworkDayClosed;
        closed.day = day;
        closed.pointId = 1;
        closed.source = "system";
        closed.commandId = commandId;
        closed.cashBefore = state.cash;
        closed.cashAfter = state.cash;
        closed.walletBefore = state.wallet;
        closed.walletAfter = state.wallet;
        storage.Append(closed);
        state.day = StateModel::Add(state.day, 1);
        state.completedDays = StateModel::Add(state.completedDays, 1);
        state.revision = StateModel::Add(state.revision, 1);
        const auto totals = StateModel::Scope(state, 0);
        (void)totals;
        storage.SaveState(state);
        storage.SaveRandom(random);
        for (const auto& point : points) {
            const auto summary = storage.SummarizeDay(day, point.id);
            storage.SaveDaySummary(summary);
        }
        auto progress = job;
        ++progress.completedDays;
        progress.status = progress.completedDays == progress.requestedDays ? JobStatus::Completed : JobStatus::Running;
        storage.SaveJob(progress);
        storage.Commit();
        return progress;
    } catch (...) {
        storage.Rollback();
        throw;
    }
}
}
