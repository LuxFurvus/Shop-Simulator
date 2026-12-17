#include <shop/Application.h>
#include "SimulationWorker.h"
#include <stdexcept>
#include <shop/StateModel.h>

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

AutomationSnapshot Application::AutomationRules(std::int64_t pointId)
{
    auto reader = storage_.OpenReadSession();
    reader->BeginRead();
    try {
        auto state = reader->LoadState();
        StateModel::Select(state, pointId);
        AutomationSnapshot snapshot;
        snapshot.revision = state.revision;
        snapshot.rules = state.rules;
        snapshot.attempts = reader->LastAutomationAttempts(pointId);
        AddEffects(snapshot.attempts);
        reader->Rollback();
        return snapshot;
    } catch (...) { reader->Rollback(); throw; }
}

std::optional<DaySummary> Application::Summary(std::int64_t day, std::int64_t pointId)
{
    if (day < 1) throw std::invalid_argument("Номер дня должен быть положительным.");
    auto reader = storage_.OpenReadSession();
    reader->BeginRead();
    try {
        if (pointId != 0) {
            auto state = reader->LoadState();
            StateModel::Select(state, pointId);
        }
        auto summary = reader->FindDaySummary(day, pointId);
        if (summary) {
            AddEffects(summary->automation);
            summary->adaptation = reader->ReadAdaptationDay(day, pointId);
        }
        reader->Rollback();
        return summary;
    } catch (...) { reader->Rollback(); throw; }
}
}
