#pragma once
#include <shop/IStorage.h>
#include <filesystem>
#include <memory>

namespace shop {
class SqliteConnection;
class StorageSqlite final : public IStorage {
private:
    std::unique_ptr<SqliteConnection> connection_;
private:
    void FillJournalSources(JournalEntry& entry, bool details);
    void Initialize(const GameState& initial, const Operation& opening);
public:
    StorageSqlite(const std::filesystem::path& path, const GameState& initial, const Operation& opening);
    ~StorageSqlite() override;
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
};
}
