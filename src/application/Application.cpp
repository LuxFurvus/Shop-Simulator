#include <shop/Application.h>
#include <shop/Ledger.h>
#include <shop/TradeRules.h>
#include <stdexcept>

namespace shop {
Application::Application(IStorage& storage) : storage_(storage) {}

StateSnapshot Application::State()
{
    const std::lock_guard lock(mutex_);
    StateSnapshot snapshot;
    snapshot.state = storage_.LoadState();
    snapshot.operations = storage_.RecentOperations(20);
    AddDevelopmentPreview(snapshot.state);
    return snapshot;
}

std::vector<Operation> Application::Operations()
{
    const std::lock_guard lock(mutex_);
    return storage_.RecentOperations(20);
}

CommandResponse Application::ExecuteLocked(const TradeCommand& command)
{
    CommandResponse response;
    const auto previous = storage_.FindCommand(command.id);
    response.state = storage_.LoadState();
    if (previous) {
        const auto& original = previous->command;
        if (original.type != command.type || original.productId != command.productId || original.quantity != command.quantity) {
            response.result.code = "command_conflict";
            response.result.message = "Этот идентификатор уже использован для другого действия.";
        } else {
            response.result = previous->result;
        }
    } else {
        const auto decision = TradeRules::Evaluate(response.state, command);
        response.result.accepted = decision.accepted;
        response.result.code = decision.code;
        response.result.message = decision.message;
        if (decision.recordEvent) {
            const auto operation = Ledger::FromDecision(response.state, command, decision);
            response.result.operationId = storage_.Append(operation);
            storage_.SaveState(decision.state);
            response.state = decision.state;
        }
        StoredCommand stored;
        stored.command = command;
        stored.result = response.result;
        storage_.SaveCommand(stored);
    }
    response.operations = storage_.RecentOperations(20);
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
    DevelopmentPreview network;
    network.title = "Торговая сеть";
    network.description = "До 3 точек · 10 товаров · отдельные кассы и склады. Расширение появится в Шаге 4.";
    network.requirements.push_back("Завершённые дни: " + days + " / 7");
    network.requirements.push_back("Общая выручка: " + revenue + " / 15 000 ₽");
    network.requirements.push_back("Без задолженности · новая точка 5 000 ₽ + перевод 1 000 ₽ из существующей кассы");
    network.requirements.push_back("Для открытия нужно 6 000 ₽ в кассе источника; новые точки имеют параметры магазина");
    state.development.push_back(store);
    state.development.push_back(network);
}

CommandResponse Application::Execute(const TradeCommand& command)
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
    const std::lock_guard lock(mutex_);
    stopping_ = true;
}
}
