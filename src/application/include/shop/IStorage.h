#pragma once
#include <shop/Contracts.h>
#include <optional>

namespace shop {
class IStorage {
public:
    virtual ~IStorage() = default;
    virtual void Begin() = 0;
    virtual void BeginRead() = 0;
    virtual void Commit() = 0;
    virtual void Rollback() noexcept = 0;
    virtual GameState LoadState() = 0;
    virtual void SaveState(const GameState& state) = 0;
    virtual std::int64_t Append(const Operation& operation) = 0;
    virtual std::vector<Operation> RecentOperations(int limit) = 0;
    virtual std::optional<StoredCommand> FindCommand(const std::string& id) = 0;
    virtual void SaveCommand(const StoredCommand& command) = 0;
    virtual JournalPage Journal(const TableQuery& query) = 0;
    virtual std::optional<JournalEntry> FindJournalEntry(std::int64_t id) = 0;
    virtual ProductPage Products(const TableQuery& query) = 0;
    virtual OperationPage Operations(const TableQuery& query) = 0;
    virtual std::optional<Operation> FindOperation(std::int64_t id) = 0;
    virtual std::vector<Operation> ReadOperationsAfter(std::int64_t id, int limit) = 0;
};
}
