#pragma once
#include <shop/IStorageReader.h>
#include <memory>

namespace shop {
class IStorage : public IStorageReader {
public:
    virtual std::vector<DemandDay> DaySales(std::int64_t day, std::int64_t pointId) = 0;
    virtual void SaveAdaptationDay(const DemandDay& result) = 0;
    virtual void ChangeAdaptation(const AdaptationCommand& command, std::int64_t day) = 0;
    virtual std::unique_ptr<IStorageReader> OpenReadSession() = 0;
    virtual void Begin() = 0;
    virtual void Commit() = 0;
    virtual void SaveState(const GameState& state) = 0;
    virtual std::int64_t Append(const Operation& operation) = 0;
    virtual std::optional<StoredCommand> FindCommand(const std::string& id) = 0;
    virtual void SaveCommand(const StoredCommand& command) = 0;
    virtual RandomState LoadRandom() = 0;
    virtual void SaveRandom(const RandomState& random) = 0;
    virtual void SaveJob(const SimulationJob& job) = 0;
    virtual std::optional<SimulationJob> LatestJob() = 0;
    virtual void InterruptJobs() = 0;
    virtual DaySummary SummarizeDay(std::int64_t day, std::int64_t pointId) = 0;
    virtual void SaveDaySummary(const DaySummary& summary) = 0;
};
}
