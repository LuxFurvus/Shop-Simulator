#pragma once
#include <shop/Contracts.h>
#include <shop/IStorage.h>
#include <mutex>
#include <memory>

namespace shop {
class SimulationWorker;
class Application {
private:
    IStorage& storage_;
    std::mutex mutex_;
    bool stopping_ = false;
    std::unique_ptr<SimulationWorker> worker_;
private:
    static std::vector<JournalEntry> RecentJournal(IStorageReader& storage);
    static void AddJournalEffects(JournalEntry& entry);
    CommandResponse ExecuteLocked(const Command& command);
    CommandResponse ExecuteCommand(const Command& command);
    static TradeDecision Evaluate(const GameState& state, const Command& command);
    static void AddDevelopmentPreview(GameState& state);
    static void CheckRevision(const GameState& state, const std::optional<std::int64_t>& expected);
    static void AddEffects(std::vector<Operation>& operations);
public:
    AdaptationSnapshot AdaptationState(std::int64_t pointId);
    CommandResponse Execute(const AdaptationCommand& command);
    explicit Application(IStorage& storage);
    ~Application();
    StateSnapshot State(std::int64_t pointId);
    CommandResponse Execute(const DevelopmentCommand& command);
    std::vector<Operation> Operations();
    CommandResponse Execute(const TradeCommand& command);
    CommandResponse Execute(const WithdrawalCommand& command);
    CommandResponse Execute(const PriceChangeCommand& command);
    CommandResponse Execute(const AutomationCommand& command);
    SimulationJob StartSimulation(const SimulationCommand& command);
    SimulationJob Execute(const EndDayCommand& command);
    std::optional<SimulationJob> SimulationStatus();
    std::optional<SimulationJob> SimulationStatus(const std::string& id);
    SimulationJob StopSimulation(const std::string& id);
    AutomationSnapshot AutomationRules(std::int64_t pointId);
    std::optional<DaySummary> Summary(std::int64_t day, std::int64_t pointId);
    JournalPage Journal(const TableQuery& query);
    std::optional<JournalEntry> JournalDetails(std::int64_t id);
    ProductPage Products(const TableQuery& query);
    OperationPage Operations(const TableQuery& query);
    std::optional<Operation> OperationDetails(std::int64_t id);
    FinancialReport Report(std::int64_t fromDay, std::int64_t toDay, std::int64_t pointId, const std::optional<std::int64_t>& expectedRevision);
    Reconciliation Reconcile(std::int64_t pointId, const std::optional<std::int64_t>& expectedRevision);
    void RequestStop();
};
}
