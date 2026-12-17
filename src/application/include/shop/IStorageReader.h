#pragma once
#include <shop/Contracts.h>

namespace shop {
class IStorageReader {
public:
    virtual AdaptationSnapshot LoadAdaptation(std::int64_t pointId) = 0;
    virtual std::vector<DemandDay> ReadAdaptationDay(std::int64_t day, std::int64_t pointId) = 0;
    virtual ~IStorageReader() = default;
    virtual void BeginRead() = 0;
    virtual void Rollback() noexcept = 0;
    virtual GameState LoadState() = 0;
    virtual std::vector<Operation> RecentOperations(int limit) = 0;
    virtual JournalPage Journal(const TableQuery& query) = 0;
    virtual std::optional<JournalEntry> FindJournalEntry(std::int64_t id) = 0;
    virtual ProductPage Products(const TableQuery& query) = 0;
    virtual OperationPage Operations(const TableQuery& query) = 0;
    virtual std::optional<Operation> FindOperation(std::int64_t id) = 0;
    virtual std::vector<Operation> ReadOperationsAfter(std::int64_t id, int limit) = 0;
    virtual std::optional<DaySummary> FindDaySummary(std::int64_t day, std::int64_t pointId) = 0;
    virtual std::vector<Operation> LastAutomationAttempts(std::int64_t pointId) = 0;
    virtual std::optional<SimulationJob> FindJob(const std::string& id) = 0;
};
}
