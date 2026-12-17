#include <shop/Application.h>
#include <shop/Ledger.h>
#include <shop/TradeRules.h>
#include <shop/Catalog.h>
#include <shop/Reporting.h>
#include <shop/StateChanged.h>
#include <shop/Automation.h>
#include <shop/CommandRejected.h>
#include <shop/StateModel.h>
#include <shop/Development.h>
#include <shop/Adaptation.h>
#include "SimulationWorker.h"
#include <stdexcept>

namespace shop {
class StorageReadScope {
private:
    IStorageReader& storage_;
public:
    explicit StorageReadScope(IStorageReader& storage) : storage_(storage) { storage_.BeginRead(); }
    ~StorageReadScope() { storage_.Rollback(); }
    StorageReadScope(const StorageReadScope&) = delete;
    StorageReadScope& operator=(const StorageReadScope&) = delete;
};

Application::Application(IStorage& storage) : storage_(storage)
{
    worker_ = std::make_unique<SimulationWorker>(storage_, mutex_);
}

Application::~Application() { RequestStop(); }

StateSnapshot Application::State(std::int64_t pointId)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    StateSnapshot snapshot;
    snapshot.state = reader->LoadState();
    StateModel::Select(snapshot.state, pointId);
    snapshot.journalEntries = RecentJournal(*reader);
    snapshot.operations = reader->RecentOperations(20);
    AddEffects(snapshot.operations);
    AddDevelopmentPreview(snapshot.state);
    return snapshot;
}

std::vector<Operation> Application::Operations()
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto operations = reader->RecentOperations(20);
    AddEffects(operations);
    return operations;
}

CommandResponse Application::ExecuteLocked(const Command& command)
{
    CommandResponse response;
    const auto previous = storage_.FindCommand(command.id);
    response.state = storage_.LoadState();
    StateModel::Select(response.state, command.pointId);
    if (previous) {
        const auto& original = previous->command;
        if (original.targetPointId != command.targetPointId || original.type != command.type || original.productId != command.productId || original.quantity != command.quantity || original.amount != command.amount || original.expectedDay != command.expectedDay || original.pointId != command.pointId || original.enabled != command.enabled) {
            response.result.code = "command_conflict";
            response.result.message = "Этот идентификатор уже использован для другого действия.";
        } else {
            response.result = previous->result;
        }
    } else {
        const bool active = worker_->Active();
        if (active) throw CommandRejected("simulation_busy", 409, "Во время расчёта дней ручные изменения заблокированы.");
        if (command.type == CommandType::Adaptation || command.type == CommandType::ResetAdaptation) {
            AdaptationCommand change;
            change.id = command.id;
            change.pointId = command.pointId;
            change.enabled = command.enabled;
            change.reset = command.type == CommandType::ResetAdaptation;
            storage_.ChangeAdaptation(change, response.state.day);
            // The financial revision is replayed from the immutable ledger.
            // Configuration has its own revision and must not change that counter.
            response.result.accepted = true;
            response.result.code = "ok";
            if (change.reset) response.result.message = "Адаптация всей сети сброшена: среднее 10, коэффициенты 1, подходящих дней 0. Деньги и финансовая история сохранены.";
            else response.result.message = change.enabled ? "Адаптация всей сети включена. Ручные продажи текущего дня войдут в обучение при его завершении; покупатели используют сохранённые веса." : "Адаптация всей сети приостановлена. Параметры сохранены; по 10 запросов на каждый товар.";
        } else if (command.type == CommandType::Upgrade || command.type == CommandType::OpenPoint || command.type == CommandType::Transfer) {
            NetworkDecision decision;
            if (command.type == CommandType::Transfer) decision = TradeRules::Transfer(response.state, command);
            else decision = Development::Evaluate(response.state, command);
            response.result.accepted = decision.accepted;
            response.result.code = decision.code;
            response.result.message = decision.message;
            if (decision.accepted) {
                storage_.SaveState(decision.state);
                for (const auto& operation : decision.operations) {
                    const auto id = storage_.Append(operation);
                    response.result.operationIds.push_back(id);
                    response.result.operationId = id;
                }
                response.state = decision.state;
            }
        } else {
            auto decision = Evaluate(response.state, command);
            response.result.accepted = decision.accepted;
            response.result.code = decision.code;
            response.result.message = decision.message;
            if (decision.recordEvent) {
                const auto operations = Ledger::FromAction(response.state, command, decision);
                for (const auto& operation : operations) {
                    const auto id = storage_.Append(operation);
                    response.result.operationIds.push_back(id);
                    response.result.operationId = id;
                }
                StateModel::Store(decision.state);
                const auto totals = StateModel::Scope(decision.state, 0);
                (void)totals;
                storage_.SaveState(decision.state);
                response.state = decision.state;
            }
        }
        StoredCommand stored;
        stored.command = command;
        stored.result = response.result;
        storage_.SaveCommand(stored);
    }
    response.journalEntries = RecentJournal(storage_);
    response.operations = storage_.RecentOperations(20);
    AddEffects(response.operations);
    AddDevelopmentPreview(response.state);
    return response;
}

CommandResponse Application::Execute(const AdaptationCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.pointId = command.pointId;
    normalized.type = command.reset ? CommandType::ResetAdaptation : CommandType::Adaptation;
    normalized.enabled = command.enabled;
    return ExecuteCommand(normalized);
}

AdaptationSnapshot Application::AdaptationState(std::int64_t pointId)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto snapshot = reader->LoadAdaptation(pointId);
    const auto weights = Adaptation::Weights(snapshot);
    const auto count = snapshot.items.size();
    for (std::size_t index = 0; index < count; ++index) snapshot.items[index].next = weights[index];
    return snapshot;
}

void Application::AddDevelopmentPreview(GameState& state)
{
    state.development = Development::Preview(state, state.pointId);
}

CommandResponse Application::ExecuteCommand(const Command& command)
{
    const std::lock_guard lock(mutex_);
    if (stopping_) {
        throw std::runtime_error("Приложение завершает работу. Новые действия не принимаются.");
    }
    const auto idLength = command.id.size();
    const auto invalidCharacter = command.id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-");
    if (idLength < 16 || idLength > 80 || invalidCharacter != std::string::npos) {
        throw std::invalid_argument("Некорректный идентификатор команды.");
    }
    storage_.Begin();
    try {
        auto response = ExecuteLocked(command);
        storage_.Commit();
        return response;
    } catch (...) {
        storage_.Rollback();
        throw;
    }
}

void Application::RequestStop()
{
    {
        const std::lock_guard lock(mutex_);
        stopping_ = true;
        worker_->RequestShutdown();
    }
    worker_->Shutdown();
}
}

namespace shop {
TradeDecision Application::Evaluate(const GameState& state, const Command& command)
{
    if (command.type == CommandType::Automation) {
        AutomationCommand automation;
        automation.id = command.id;
        automation.rule.pointId = command.pointId;
        automation.rule.productId = command.productId;
        automation.rule.enabled = command.enabled;
        automation.rule.threshold = command.quantity;
        automation.rule.target = command.amount;
        return Automation::Change(state, automation);
    }
    if (command.type == CommandType::Supply || command.type == CommandType::Sale) {
        TradeCommand trade;
        trade.id = command.id;
        trade.pointId = command.pointId;
        trade.type = command.type;
        trade.productId = command.productId;
        trade.quantity = command.quantity;
        return TradeRules::Evaluate(state, trade);
    }
    if (command.type == CommandType::Withdraw) {
        WithdrawalCommand withdrawal;
        withdrawal.id = command.id;
        withdrawal.pointId = command.pointId;
        withdrawal.amount = command.amount;
        return TradeRules::Withdraw(state, withdrawal);
    }
    if (command.type == CommandType::Price) {
        PriceChangeCommand price;
        price.id = command.id;
        price.pointId = command.pointId;
        price.productId = command.productId;
        price.retailPrice = command.amount;
        return Catalog::ChangePrice(state, price);
    }
    EndDayCommand day;
    day.id = command.id;
    day.expectedDay = command.expectedDay;
    return TradeRules::EndDay(state, day);
}

CommandResponse Application::Execute(const TradeCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = command.type;
    normalized.pointId = command.pointId;
    normalized.productId = command.productId;
    normalized.quantity = command.quantity;
    return ExecuteCommand(normalized);
}

CommandResponse Application::Execute(const WithdrawalCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::Withdraw;
    normalized.pointId = command.pointId;
    normalized.amount = command.amount;
    return ExecuteCommand(normalized);
}

CommandResponse Application::Execute(const PriceChangeCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::Price;
    normalized.pointId = command.pointId;
    normalized.productId = command.productId;
    normalized.amount = command.retailPrice;
    return ExecuteCommand(normalized);
}

SimulationJob Application::Execute(const EndDayCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::EndDay;
    normalized.expectedDay = command.expectedDay;
    normalized.quantity = 1;
    return worker_->Start(normalized);
}

ProductPage Application::Products(const TableQuery& query)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto state = reader->LoadState();
    if (query.pointId != 0) StateModel::Select(state, query.pointId);
    CheckRevision(state, query.expectedRevision);
    return reader->Products(query);
}

OperationPage Application::Operations(const TableQuery& query)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto state = reader->LoadState();
    if (query.pointId != 0) StateModel::Select(state, query.pointId);
    CheckRevision(state, query.expectedRevision);
    auto page = reader->Operations(query);
    AddEffects(page.items);
    return page;
}

std::optional<Operation> Application::OperationDetails(std::int64_t id)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto operation = reader->FindOperation(id);
    if (operation) Ledger::AddEffects(*operation);
    return operation;
}

FinancialReport Application::Report(std::int64_t fromDay, std::int64_t toDay, std::int64_t pointId, const std::optional<std::int64_t>& expectedRevision)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    const auto current = reader->LoadState();
    CheckRevision(current, expectedRevision);
    const auto initial = Catalog::InitialState();
    if (pointId != 0) {
        auto selected = current;
        StateModel::Select(selected, pointId);
    }
    const auto beginning = StateModel::Scope(initial, pointId);
    auto report = Reporting::Start(fromDay, toDay, current, beginning);
    report.pointId = pointId;
    auto replay = Ledger::StartReplay(initial);
    std::int64_t cursor = 0;
    while (true) {
        const auto batch = reader->ReadOperationsAfter(cursor, 500);
        const bool empty = batch.empty();
        if (empty) break;
        for (const auto& operation : batch) {
            Ledger::Replay(replay, operation);
            if (replay.complete) Reporting::Accumulate(report, operation, replay.state);
            cursor = operation.id;
            if (!replay.complete) break;
        }
        if (!replay.complete) break;
    }
    const auto checked = Reporting::Reconcile(replay, current, 0);
    if (!checked.matched) {
        throw std::invalid_argument("Журнал и состояние расходятся. Выполните сверку для просмотра подробностей; отчёт не подтверждён.");
    }
    Reporting::Finish(report);
    return report;
}

Reconciliation Application::Reconcile(std::int64_t pointId, const std::optional<std::int64_t>& expectedRevision)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    const auto current = reader->LoadState();
    CheckRevision(current, expectedRevision);
    const auto initial = Catalog::InitialState();
    auto replay = Ledger::StartReplay(initial);
    std::int64_t cursor = 0;
    std::int64_t count = 0;
    while (true) {
        const auto batch = reader->ReadOperationsAfter(cursor, 500);
        const bool empty = batch.empty();
        if (empty) break;
        for (const auto& operation : batch) {
            Ledger::Replay(replay, operation);
            cursor = operation.id;
            ++count;
            if (!replay.complete) break;
        }
        if (!replay.complete) break;
    }
    auto result = Reporting::Reconcile(replay, current, count);
    if (pointId != 0) {
        auto selected = current;
        StateModel::Select(selected, pointId);
        std::vector<Discrepancy> filtered;
        for (const auto& difference : result.discrepancies) {
            if (difference.pointId == 0 || difference.pointId == pointId) filtered.push_back(difference);
        }
        result.discrepancies = filtered;
        const bool empty = filtered.empty();
        result.matched = result.complete && empty;
    }
    return result;
}
}

namespace shop {
void Application::CheckRevision(const GameState& state, const std::optional<std::int64_t>& expected)
{
    if (expected && *expected != state.revision) throw StateChanged(state.revision);
}

void Application::AddEffects(std::vector<Operation>& operations)
{
    for (auto& operation : operations) Ledger::AddEffects(operation);
}
}

namespace shop {
void Application::AddJournalEffects(JournalEntry& entry)
{
    Ledger::AddEffects(entry.operation);
    AddEffects(entry.sourceOperations);
}

std::vector<JournalEntry> Application::RecentJournal(IStorageReader& storage)
{
    TableQuery query;
    query.descending = true;
    auto page = storage.Journal(query);
    const auto size = page.items.size();
    if (size > 20) page.items.resize(20);
    for (auto& entry : page.items) AddJournalEffects(entry);
    return page.items;
}

JournalPage Application::Journal(const TableQuery& query)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto state = reader->LoadState();
    if (query.pointId != 0) StateModel::Select(state, query.pointId);
    CheckRevision(state, query.expectedRevision);
    auto page = reader->Journal(query);
    for (auto& entry : page.items) AddJournalEffects(entry);
    return page;
}

std::optional<JournalEntry> Application::JournalDetails(std::int64_t id)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    auto entry = reader->FindJournalEntry(id);
    if (entry) AddJournalEffects(*entry);
    return entry;
}
}

namespace shop {
CommandResponse Application::Execute(const DevelopmentCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = command.type;
    normalized.pointId = command.pointId;
    normalized.targetPointId = command.targetPointId;
    normalized.amount = command.amount;
    return ExecuteCommand(normalized);
}
}
