#include <shop/Application.h>
#include "SimulationWorker.h"
#include <stdexcept>

namespace shop {
CommandResponse Application::Execute(const AutomationCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::Automation;
    normalized.pointId = command.rule.pointId;
    normalized.productId = command.rule.productId;
    normalized.enabled = command.rule.enabled;
    normalized.quantity = command.rule.threshold;
    normalized.amount = command.rule.target;
    return ExecuteCommand(normalized);
}

SimulationJob Application::StartSimulation(const SimulationCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::Simulation;
    normalized.expectedDay = command.expectedDay;
    normalized.quantity = command.days;
    return worker_->Start(normalized);
}

std::optional<SimulationJob> Application::SimulationStatus() { return worker_->Current(); }
std::optional<SimulationJob> Application::SimulationStatus(const std::string& id) { return worker_->Find(id); }
SimulationJob Application::StopSimulation(const std::string& id) { return worker_->Stop(id); }

AutomationSnapshot Application::AutomationRules()
{
    auto reader = storage_.OpenReadSession();
    reader->BeginRead();
    try {
        const auto state = reader->LoadState();
        AutomationSnapshot snapshot;
        snapshot.revision = state.revision;
        snapshot.rules = state.rules;
        snapshot.attempts = reader->LastAutomationAttempts();
        AddEffects(snapshot.attempts);
        reader->Rollback();
        return snapshot;
    } catch (...) { reader->Rollback(); throw; }
}

std::optional<DaySummary> Application::Summary(std::int64_t day)
{
    if (day < 1) throw std::invalid_argument("Номер дня должен быть положительным.");
    auto reader = storage_.OpenReadSession();
    reader->BeginRead();
    try {
        auto summary = reader->FindDaySummary(day);
        if (summary) AddEffects(summary->automation);
        reader->Rollback();
        return summary;
    } catch (...) { reader->Rollback(); throw; }
}
}
