#pragma once
#include <shop/Contracts.h>
#include <shop/IStorage.h>
#include <mutex>

namespace shop {
class Application {
private:
    IStorage& storage_;
    std::mutex mutex_;
    bool stopping_ = false;
private:
    std::vector<JournalEntry> RecentJournal();
    static void AddJournalEffects(JournalEntry& entry);
    CommandResponse ExecuteLocked(const Command& command);
    CommandResponse ExecuteCommand(const Command& command);
    static TradeDecision Evaluate(const GameState& state, const Command& command);
    static void AddDevelopmentPreview(GameState& state);
    static void CheckRevision(const GameState& state, const std::optional<std::int64_t>& expected);
    static void AddEffects(std::vector<Operation>& operations);
public:
    explicit Application(IStorage& storage);
    StateSnapshot State();
    std::vector<Operation> Operations();
    CommandResponse Execute(const TradeCommand& command);
    CommandResponse Execute(const WithdrawalCommand& command);
    CommandResponse Execute(const PriceChangeCommand& command);
    CommandResponse Execute(const EndDayCommand& command);
    JournalPage Journal(const TableQuery& query);
    std::optional<JournalEntry> JournalDetails(std::int64_t id);
    ProductPage Products(const TableQuery& query);
    OperationPage Operations(const TableQuery& query);
    std::optional<Operation> OperationDetails(std::int64_t id);
    FinancialReport Report(std::int64_t fromDay, std::int64_t toDay, const std::optional<std::int64_t>& expectedRevision);
    Reconciliation Reconcile(const std::optional<std::int64_t>& expectedRevision);
    void RequestStop();
};
}
