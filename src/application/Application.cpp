#include <shop/Application.h>
#include <shop/Ledger.h>
#include <shop/TradeRules.h>
#include <shop/Catalog.h>
#include <shop/Reporting.h>
#include <shop/StateChanged.h>
#include <shop/Automation.h>
#include <shop/CommandRejected.h>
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

StateSnapshot Application::State()
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    StateSnapshot snapshot;
    snapshot.state = reader->LoadState();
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
    if (previous) {
        const auto& original = previous->command;
        if (original.type != command.type || original.productId != command.productId || original.quantity != command.quantity || original.amount != command.amount || original.expectedDay != command.expectedDay || original.pointId != command.pointId || original.enabled != command.enabled) {
            response.result.code = "command_conflict";
            response.result.message = "Этот идентификатор уже использован для другого действия.";
        } else {
            response.result = previous->result;
        }
    } else {
        const bool active = worker_->Active();
        if (active) throw CommandRejected("simulation_busy", 409, "Во время расчёта дней ручные изменения заблокированы.");
        const auto decision = Evaluate(response.state, command);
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
            storage_.SaveState(decision.state);
            response.state = decision.state;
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

void Application::AddDevelopmentPreview(GameState& state)
{
    state.development.clear();
    const auto days = std::to_string(state.completedDays);
    const auto revenueRubles = state.revenue / 100;
    const auto revenue = std::to_string(revenueRubles);
    DevelopmentPreview store;
    store.title = "Магазин";
    store.description = "6 товаров · 400 мест · аренда 150 ₽/день. Расширение появится в Шаге 4.";
    store.requirements.push_back("Завершённые дни: " + days + " / 3");
    store.requirements.push_back("Выручка: " + revenue + " / 5 000 ₽");
    store.requirements.push_back("Без задолженности · стоимость перехода 2 000 ₽");
    if (state.cash < 0) store.requirements.push_back("Расширение заблокировано: есть задолженность по аренде.");
    DevelopmentPreview network;
    network.title = "Торговая сеть";
    network.description = "До 3 точек · 10 товаров · отдельные кассы и склады. Расширение появится в Шаге 4.";
    network.requirements.push_back("Завершённые дни: " + days + " / 7");
    network.requirements.push_back("Общая выручка: " + revenue + " / 15 000 ₽");
    network.requirements.push_back("Без задолженности · новая точка 5 000 ₽ + перевод 1 000 ₽ из существующей кассы");
    network.requirements.push_back("Для открытия нужно 6 000 ₽ в кассе источника; новые точки имеют параметры магазина");
    if (state.cash < 0) network.requirements.push_back("Расширение заблокировано: есть задолженность по аренде.");
    state.development.push_back(store);
    state.development.push_back(network);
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
        trade.type = command.type;
        trade.productId = command.productId;
        trade.quantity = command.quantity;
        return TradeRules::Evaluate(state, trade);
    }
    if (command.type == CommandType::Withdraw) {
        WithdrawalCommand withdrawal;
        withdrawal.id = command.id;
        withdrawal.amount = command.amount;
        return TradeRules::Withdraw(state, withdrawal);
    }
    if (command.type == CommandType::Price) {
        PriceChangeCommand price;
        price.id = command.id;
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
    normalized.productId = command.productId;
    normalized.quantity = command.quantity;
    return ExecuteCommand(normalized);
}

CommandResponse Application::Execute(const WithdrawalCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::Withdraw;
    normalized.amount = command.amount;
    return ExecuteCommand(normalized);
}

CommandResponse Application::Execute(const PriceChangeCommand& command)
{
    Command normalized;
    normalized.id = command.id;
    normalized.type = CommandType::Price;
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
    const auto state = reader->LoadState();
    CheckRevision(state, query.expectedRevision);
    return reader->Products(query);
}

OperationPage Application::Operations(const TableQuery& query)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    const auto state = reader->LoadState();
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

FinancialReport Application::Report(std::int64_t fromDay, std::int64_t toDay, const std::optional<std::int64_t>& expectedRevision)
{
    auto reader = storage_.OpenReadSession();
    const StorageReadScope read(*reader);
    const auto current = reader->LoadState();
    CheckRevision(current, expectedRevision);
    const auto initial = Catalog::InitialState();
    auto report = Reporting::Start(fromDay, toDay, current, initial);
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

Reconciliation Application::Reconcile(const std::optional<std::int64_t>& expectedRevision)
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
    return Reporting::Reconcile(replay, current, count);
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
    const auto state = reader->LoadState();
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
