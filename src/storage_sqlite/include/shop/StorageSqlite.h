#pragma once
#include <shop/IStorage.h>
#include <filesystem>
#include <memory>

namespace shop {
class SqliteConnection;
class SqliteStatement;
class StorageSqlite final : public IStorage {
private:
    std::unique_ptr<SqliteConnection> connection_;
    std::filesystem::path path_;
    bool reader_ = false;
private:
    explicit StorageSqlite(const std::filesystem::path& path);
    static DemandDay ReadDemandDay(SqliteStatement& query);
    void FillJournalSources(JournalEntry& entry, bool details);
    void Initialize(const GameState& initial, const Operation& opening, const RandomState& random);
    void LoadSummaryProducts(DaySummary& summary);
    static SimulationJob ReadJob(SqliteStatement& statement);
public:
    AdaptationSnapshot LoadAdaptation(std::int64_t pointId) override;
    std::vector<DemandDay> ReadAdaptationDay(std::int64_t day, std::int64_t pointId) override;
    std::vector<DemandDay> DaySales(std::int64_t day, std::int64_t pointId) override;
    void SaveAdaptationDay(const DemandDay& result) override;
    void ChangeAdaptation(const AdaptationCommand& command, std::int64_t day) override;
    StorageSqlite(const std::filesystem::path& path, const GameState& initial, const Operation& opening, const RandomState& random);
    ~StorageSqlite() override;
    void Checkpoint();
    void Begin() override;
    void BeginRead() override;
    void Commit() override;
    void Rollback() noexcept override;
    GameState LoadState() override;
    void SaveState(const GameState& state) override;
    std::int64_t Append(const Operation& operation) override;
    std::vector<Operation> RecentOperations(int limit) override;
    std::optional<StoredCommand> FindCommand(const std::string& id) override;
    void SaveCommand(const StoredCommand& command) override;
    JournalPage Journal(const TableQuery& query) override;
    std::optional<JournalEntry> FindJournalEntry(std::int64_t id) override;
    ProductPage Products(const TableQuery& query) override;
    OperationPage Operations(const TableQuery& query) override;
    std::optional<Operation> FindOperation(std::int64_t id) override;
    std::vector<Operation> ReadOperationsAfter(std::int64_t id, int limit) override;
    std::unique_ptr<IStorageReader> OpenReadSession() override;
    RandomState LoadRandom() override;
    void SaveRandom(const RandomState& random) override;
    void SaveJob(const SimulationJob& job) override;
    std::optional<SimulationJob> FindJob(const std::string& id) override;
    std::optional<SimulationJob> LatestJob() override;
    void InterruptJobs() override;
    DaySummary SummarizeDay(std::int64_t day, std::int64_t pointId) override;
    void SaveDaySummary(const DaySummary& summary) override;
    std::optional<DaySummary> FindDaySummary(std::int64_t day, std::int64_t pointId) override;
    std::vector<Operation> LastAutomationAttempts(std::int64_t pointId) override;
};
}
