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
    CommandResponse ExecuteLocked(const Command& command);
    CommandResponse ExecuteCommand(const Command& command);
    static TradeDecision Evaluate(const GameState& state, const Command& command);
    static void AddDevelopmentPreview(GameState& state);
public:
    explicit Application(IStorage& storage);
    StateSnapshot State();
    std::vector<Operation> Operations();
    CommandResponse Execute(const TradeCommand& command);
    CommandResponse Execute(const WithdrawalCommand& command);
    CommandResponse Execute(const PriceChangeCommand& command);
    CommandResponse Execute(const EndDayCommand& command);
    ProductPage Products(const TableQuery& query);
    OperationPage Operations(const TableQuery& query);
    std::optional<Operation> OperationDetails(std::int64_t id);
    FinancialReport Report(std::int64_t fromDay, std::int64_t toDay);
    Reconciliation Reconcile();
    void RequestStop();
};
}
