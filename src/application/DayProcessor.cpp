#include "DayProcessor.h"
#include <shop/Automation.h>
#include <shop/Simulation.h>
#include <shop/TradeRules.h>
#include <shop/Ledger.h>
#include <limits>
#include <stdexcept>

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
        // Catalog order, independent of browser sorting and rule storage order.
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
        const auto random = storage.LoadRandom();
        const auto customers = Simulation::Customers(state.products, random);
        for (const auto& productId : customers.products) {
            TradeCommand command;
            command.id = commandId;
            command.type = CommandType::Sale;
            command.productId = productId;
            command.quantity = 1;
            Trade(storage, state, command, "simulation");
        }
        EndDayCommand close;
        close.id = commandId;
        close.expectedDay = day;
        const auto decision = TradeRules::EndDay(state, close);
        if (!decision.accepted) throw std::runtime_error(decision.message);
        Command normalized;
        normalized.id = commandId;
        normalized.type = CommandType::EndDay;
        normalized.expectedDay = day;
        const auto operations = Ledger::FromAction(state, normalized, decision);
        for (const auto& operation : operations) storage.Append(operation);
        storage.SaveState(decision.state);
        storage.SaveRandom(customers.random);
        const auto summary = storage.SummarizeDay(day);
        storage.SaveDaySummary(summary);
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
