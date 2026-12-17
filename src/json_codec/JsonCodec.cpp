#include <shop/JsonCodec.h>
#include <nlohmann/json.hpp>
#include <charconv>
#include <limits>
#include <stdexcept>
#include <shop/StateModel.h>

namespace shop {
class JsonInput {
public:
    static nlohmann::json Object(const std::string& body, std::size_t count);
    static std::string String(const nlohmann::json& json, const std::string& key);
    static std::int64_t Integer(const nlohmann::json& json, const std::string& key);
    static std::int64_t Nonnegative(const nlohmann::json& json, const std::string& key);
    static bool Boolean(const nlohmann::json& json, const std::string& key);
};

class JsonBuilder {
public:
    static nlohmann::json DemandParametersValue(const DemandParameters& parameters);
    static nlohmann::json DemandWeightValue(const DemandWeight& weight);
    static nlohmann::json DemandDayValue(const DemandDay& day);
    static std::string OperationName(OperationType type);
    static nlohmann::json JournalValue(const JournalEntry& entry);
    static nlohmann::json JournalEntries(const std::vector<JournalEntry>& entries);
    static nlohmann::json ProductValue(const Product& product);
    static nlohmann::json State(const GameState& state);
    static nlohmann::json RuleValue(const AutomationRule& rule);
    static nlohmann::json JobValue(const SimulationJob& job);
    static nlohmann::json OperationValue(const Operation& operation);
    static nlohmann::json Operations(const std::vector<Operation>& operations);
    static nlohmann::json Differences(const std::vector<Discrepancy>& differences);
    static nlohmann::json Page(std::int64_t page, std::int64_t total, std::int64_t pages, std::int64_t revision);
};

nlohmann::json JsonInput::Object(const std::string& body, std::size_t count)
{
    try {
        auto json = nlohmann::json::parse(body);
        const bool object = json.is_object();
        const auto size = json.size();
        if (!object || size != count) throw std::invalid_argument("Неверный набор полей команды.");
        return json;
    } catch (const nlohmann::json::exception&) {
        throw std::invalid_argument("Некорректный JSON команды.");
    }
}

std::string JsonInput::String(const nlohmann::json& json, const std::string& key)
{
    const auto found = json.find(key);
    const auto end = json.end();
    if (found == end) throw std::invalid_argument("Отсутствует обязательное поле: " + key);
    const bool string = found->is_string();
    if (!string) throw std::invalid_argument("Поле должно быть строкой: " + key);
    return found->get<std::string>();
}

std::int64_t JsonInput::Integer(const nlohmann::json& json, const std::string& key)
{
    const auto found = json.find(key);
    const auto end = json.end();
    if (found == end) throw std::invalid_argument("Отсутствует обязательное поле: " + key);
    const bool integer = found->is_number_integer();
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    if (!integer || *found < 1 || *found > maximum) throw std::invalid_argument("Ожидается положительное целое число: " + key);
    return found->get<std::int64_t>();
}

std::int64_t JsonCodec::Number(const std::string& text)
{
    const auto size = text.size();
    const auto invalid = text.find_first_not_of("0123456789");
    if (size == 0 || size > 19 || invalid != std::string::npos) throw std::invalid_argument("Ожидается целое неотрицательное число в допустимом диапазоне.");
    const auto* begin = text.data();
    const auto* end = begin + size;
    std::int64_t value = 0;
    const auto parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) throw std::invalid_argument("Число превышает допустимый диапазон.");
    return value;
}

std::int64_t JsonInput::Nonnegative(const nlohmann::json& json, const std::string& key)
{
    const auto found = json.find(key);
    const auto end = json.end();
    if (found == end) throw std::invalid_argument("Отсутствует поле: " + key);
    const bool integer = found->is_number_integer();
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    if (!integer || *found < 0 || *found > maximum) throw std::invalid_argument("Ожидается целое неотрицательное число: " + key);
    return found->get<std::int64_t>();
}

bool JsonInput::Boolean(const nlohmann::json& json, const std::string& key)
{
    const auto found = json.find(key);
    const auto end = json.end();
    if (found == end) throw std::invalid_argument("Отсутствует поле: " + key);
    const bool boolean = found->is_boolean();
    if (!boolean) throw std::invalid_argument("Ожидается логическое значение: " + key);
    return found->get<bool>();
}

std::string JsonBuilder::OperationName(OperationType type)
{
    switch (type) {
    case OperationType::Opening: return "opening";
    case OperationType::Supply: return "supply";
    case OperationType::Sale: return "sale";
    case OperationType::Unfulfilled: return "unfulfilled";
    case OperationType::Withdrawal: return "withdrawal";
    case OperationType::PriceChange: return "price_change";
    case OperationType::RentAccrued: return "rent_accrued";
    case OperationType::DebtPayment: return "debt_payment";
    case OperationType::DayClosed: return "day_closed";
    case OperationType::AutoSupplyRejected: return "auto_supply_rejected";
    case OperationType::AutomationRuleChanged: return "automation_rule_changed";
    case OperationType::PointUpgraded: return "point_upgraded";
    case OperationType::ExpansionExpense: return "expansion_expense";
    case OperationType::PointOpened: return "point_opened";
    case OperationType::TransferOut: return "transfer_out";
    case OperationType::TransferIn: return "transfer_in";
    case OperationType::NetworkStageChanged: return "network_stage_changed";
    case OperationType::NetworkDayClosed: return "network_day_closed";
    }
    throw std::runtime_error("Некорректный тип операции в сохранении.");
}

int JsonCodec::OperationTypeIndex(const std::string& name)
{
    if (name.empty()) return -1;
    for (int index = 0; index <= 17; ++index) {
        const auto type = static_cast<OperationType>(index);
        const auto current = JsonBuilder::OperationName(type);
        if (name == current) return index;
    }
    throw std::invalid_argument("Неизвестный тип операции.");
}

nlohmann::json JsonBuilder::ProductValue(const Product& product)
{
    nlohmann::json item;
    item["id"] = product.id;
    item["name"] = product.name;
    item["purchasePrice"] = std::to_string(product.purchasePrice);
    item["retailPrice"] = std::to_string(product.retailPrice);
    item["stock"] = product.stock;
    return item;
}

nlohmann::json JsonBuilder::State(const GameState& state)
{
    nlohmann::json result;
    result["pointId"] = state.pointId;
    result["pointName"] = state.pointName;
    result["rent"] = std::to_string(state.rent);
    const auto stageNumber = static_cast<int>(state.stage);
    result["stage"] = stageNumber;
    auto points = nlohmann::json::array();
    for (const auto& point : state.points) {
        nlohmann::json item;
        item["id"] = point.id;
        item["name"] = point.name;
        item["openedDay"] = point.openedDay;
        item["cash"] = std::to_string(point.cash);
        item["revenue"] = std::to_string(point.revenue);
        item["capacity"] = point.capacity;
        item["rent"] = std::to_string(point.rent);
        points.push_back(item);
    }
    result["points"] = points;
    const auto network = StateModel::Scope(state, 0);
    result["networkCash"] = std::to_string(network.cash);
    result["networkRevenue"] = std::to_string(network.revenue);
    result["cash"] = std::to_string(state.cash);
    result["wallet"] = std::to_string(state.wallet);
    result["revenue"] = std::to_string(state.revenue);
    result["revision"] = std::to_string(state.revision);
    result["capacity"] = state.capacity;
    result["day"] = state.day;
    result["completedDays"] = state.completedDays;
    std::int64_t used = 0;
    auto products = nlohmann::json::array();
    for (const auto& product : state.products) {
        const auto item = ProductValue(product);
        products.push_back(item);
        used += product.stock;
    }
    result["used"] = used;
    result["products"] = products;
    const auto productCount = state.products.size();
    result["requestsPerDay"] = productCount * 10;
    auto rules = nlohmann::json::array();
    for (const auto& rule : state.rules) {
        const auto item = RuleValue(rule);
        rules.push_back(item);
    }
    result["rules"] = rules;
    auto development = nlohmann::json::array();
    for (const auto& stage : state.development) {
        nlohmann::json item;
        item["title"] = stage.title;
        item["description"] = stage.description;
        item["requirements"] = stage.requirements;
        item["available"] = stage.available;
        item["cost"] = std::to_string(stage.cost);
        item["transfer"] = std::to_string(stage.transfer);
        item["action"] = stage.action;
        auto conditions = nlohmann::json::array();
        for (const auto& condition : stage.conditions) {
            nlohmann::json value;
            value["code"] = condition.code;
            value["current"] = std::to_string(condition.current);
            value["required"] = std::to_string(condition.required);
            value["fulfilled"] = condition.fulfilled;
            value["message"] = condition.message;
            conditions.push_back(value);
        }
        item["conditions"] = conditions;
        development.push_back(item);
    }
    result["development"] = development;
    return result;
}

nlohmann::json JsonBuilder::OperationValue(const Operation& operation)
{
    nlohmann::json item;
    item["relatedPointId"] = operation.relatedPointId;
    item["transferId"] = operation.transferId;
    item["capacityBefore"] = operation.capacityBefore;
    item["capacityAfter"] = operation.capacityAfter;
    item["rentBefore"] = std::to_string(operation.rentBefore);
    item["rentAfter"] = std::to_string(operation.rentAfter);
    item["stageBefore"] = static_cast<int>(operation.stageBefore);
    item["stageAfter"] = static_cast<int>(operation.stageAfter);
    item["modelVersion"] = operation.modelVersion;
    item["id"] = std::to_string(operation.id);
    item["order"] = std::to_string(operation.id);
    item["day"] = operation.day;
    item["pointId"] = operation.pointId;
    item["type"] = OperationName(operation.type);
    item["source"] = operation.source;
    item["commandId"] = operation.commandId;
    item["productId"] = operation.productId;
    item["productName"] = operation.productName;
    item["quantity"] = operation.quantity;
    item["price"] = std::to_string(operation.price);
    item["total"] = std::to_string(operation.total);
    item["cashDelta"] = std::to_string(operation.cashDelta);
    item["debtDelta"] = std::to_string(operation.debtDelta);
    item["walletDelta"] = std::to_string(operation.walletDelta);
    item["nextDay"] = operation.nextDay;
    item["cashBefore"] = std::to_string(operation.cashBefore);
    item["cashAfter"] = std::to_string(operation.cashAfter);
    item["stockBefore"] = operation.stockBefore;
    item["stockAfter"] = operation.stockAfter;
    item["debtBefore"] = std::to_string(operation.debtBefore);
    item["debtAfter"] = std::to_string(operation.debtAfter);
    item["walletBefore"] = std::to_string(operation.walletBefore);
    item["walletAfter"] = std::to_string(operation.walletAfter);
    item["priceBefore"] = std::to_string(operation.priceBefore);
    item["priceAfter"] = std::to_string(operation.priceAfter);
    item["reason"] = operation.reason;
    if (operation.type == OperationType::AutoSupplyRejected && operation.quantity > 0 && operation.price > 0) {
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        if (operation.quantity > maximum / operation.price) throw std::overflow_error("Некорректная стоимость отклонённого заказа.");
        const auto requested = operation.quantity * operation.price;
        item["requestedTotal"] = std::to_string(requested);
    }
    item["hasRuleChange"] = operation.hasRuleChange;
    if (operation.hasRuleChange) {
        item["ruleBefore"] = RuleValue(operation.ruleBefore);
        item["ruleAfter"] = RuleValue(operation.ruleAfter);
    }
    return item;
}

nlohmann::json JsonBuilder::RuleValue(const AutomationRule& rule)
{
    nlohmann::json item;
    item["pointId"] = rule.pointId;
    item["productId"] = rule.productId;
    item["enabled"] = rule.enabled;
    item["threshold"] = rule.threshold;
    item["target"] = rule.target;
    return item;
}

nlohmann::json JsonBuilder::JobValue(const SimulationJob& job)
{
    nlohmann::json item;
    item["id"] = job.id;
    item["startDay"] = job.startDay;
    item["requestedDays"] = job.requestedDays;
    item["completedDays"] = job.completedDays;
    item["error"] = job.error;
    switch (job.status) {
    case JobStatus::Queued: item["status"] = "queued"; break;
    case JobStatus::Running: item["status"] = "running"; break;
    case JobStatus::Stopping: item["status"] = "stopping"; break;
    case JobStatus::Completed: item["status"] = "completed"; break;
    case JobStatus::Cancelled: item["status"] = "cancelled"; break;
    case JobStatus::Interrupted: item["status"] = "interrupted"; break;
    case JobStatus::Failed: item["status"] = "failed"; break;
    }
    return item;
}

AutomationCommand JsonCodec::DecodeAutomation(const std::string& body)
{
    const auto json = JsonInput::Object(body, 6);
    AutomationCommand command;
    command.id = JsonInput::String(json, "id");
    command.rule.pointId = JsonInput::Integer(json, "pointId");
    command.rule.productId = JsonInput::String(json, "productId");
    command.rule.enabled = JsonInput::Boolean(json, "enabled");
    command.rule.threshold = JsonInput::Nonnegative(json, "threshold");
    command.rule.target = JsonInput::Nonnegative(json, "target");
    return command;
}

SimulationCommand JsonCodec::DecodeSimulation(const std::string& body)
{
    const auto json = JsonInput::Object(body, 3);
    SimulationCommand command;
    command.id = JsonInput::String(json, "id");
    command.expectedDay = JsonInput::Integer(json, "expectedDay");
    command.days = JsonInput::Integer(json, "days");
    return command;
}

std::string JsonCodec::Job(const std::optional<SimulationJob>& job)
{
    nlohmann::json json;
    if (job) json["job"] = JsonBuilder::JobValue(*job);
    else json["job"] = nullptr;
    return json.dump();
}

std::string JsonCodec::Automation(const AutomationSnapshot& snapshot)
{
    nlohmann::json json;
    json["revision"] = std::to_string(snapshot.revision);
    auto rules = nlohmann::json::array();
    for (const auto& rule : snapshot.rules) {
        const auto item = JsonBuilder::RuleValue(rule);
        rules.push_back(item);
    }
    json["rules"] = rules;
    json["attempts"] = JsonBuilder::Operations(snapshot.attempts);
    return json.dump();
}

std::string JsonCodec::Summary(const DaySummary& summary)
{
    nlohmann::json json;
    json["day"] = summary.day;
    json["pointId"] = summary.pointId;
    json["requests"] = summary.requests;
    json["purchasesCount"] = summary.purchasesCount;
    json["unfulfilled"] = summary.unfulfilled;
    json["revenue"] = std::to_string(summary.revenue);
    json["purchases"] = std::to_string(summary.purchases);
    json["rent"] = std::to_string(summary.rent);
    json["expansion"] = std::to_string(summary.expansion);
    json["result"] = std::to_string(summary.result);
    json["cash"] = std::to_string(summary.cash);
    json["wallet"] = std::to_string(summary.wallet);
    auto products = nlohmann::json::array();
    for (const auto& product : summary.products) {
        const auto item = JsonBuilder::ProductValue(product);
        products.push_back(item);
    }
    json["products"] = products;
    json["automation"] = JsonBuilder::Operations(summary.automation);
    auto adaptation = nlohmann::json::array();
    for (const auto& day : summary.adaptation) {
        const auto item = JsonBuilder::DemandDayValue(day);
        adaptation.push_back(item);
    }
    json["adaptation"] = adaptation;
    return json.dump();
}

nlohmann::json JsonBuilder::DemandParametersValue(const DemandParameters& parameters)
{
    nlohmann::json json;
    json["average"] = parameters.average;
    json["coefficient"] = parameters.coefficient;
    json["suitableDays"] = std::to_string(parameters.suitableDays);
    json["lastDay"] = parameters.lastDay;
    return json;
}

nlohmann::json JsonBuilder::DemandWeightValue(const DemandWeight& weight)
{
    nlohmann::json json;
    json["weight"] = weight.weight;
    json["probability"] = weight.probability;
    json["expectedRequests"] = weight.expectedRequests;
    return json;
}

nlohmann::json JsonBuilder::DemandDayValue(const DemandDay& day)
{
    nlohmann::json json;
    json["day"] = day.day;
    json["pointId"] = day.pointId;
    json["productId"] = day.productId;
    json["productName"] = day.productName;
    json["enabled"] = day.enabled;
    json["algorithm"] = day.algorithm;
    json["manualSales"] = std::to_string(day.manualSales);
    json["simulatedSales"] = std::to_string(day.simulatedSales);
    json["sales"] = std::to_string(day.sales);
    json["requests"] = day.requests;
    json["startingStock"] = day.startingStock;
    json["exhaustedOperationId"] = std::to_string(day.exhaustedOperationId);
    json["suitable"] = day.suitable;
    json["reason"] = day.reason;
    json["applied"] = DemandWeightValue(day.applied);
    json["before"] = DemandParametersValue(day.before);
    json["after"] = DemandParametersValue(day.after);
    return json;
}

AdaptationCommand JsonCodec::DecodeAdaptation(const std::string& body, bool reset)
{
    const std::size_t count = reset ? 2 : 3;
    const auto json = JsonInput::Object(body, count);
    AdaptationCommand command;
    command.id = JsonInput::String(json, "id");
    command.pointId = JsonInput::Integer(json, "pointId");
    command.reset = reset;
    if (!reset) command.enabled = JsonInput::Boolean(json, "enabled");
    return command;
}

std::string JsonCodec::Adaptation(const AdaptationSnapshot& snapshot)
{
    nlohmann::json json;
    json["enabled"] = snapshot.enabled;
    json["revision"] = std::to_string(snapshot.revision);
    json["pointId"] = snapshot.pointId;
    auto items = nlohmann::json::array();
    for (const auto& item : snapshot.items) {
        nlohmann::json row;
        row["pointId"] = item.pointId;
        row["productId"] = item.productId;
        row["productName"] = item.productName;
        row["parameters"] = JsonBuilder::DemandParametersValue(item.parameters);
        row["next"] = JsonBuilder::DemandWeightValue(item.next);
        row["latest"] = nullptr;
        if (item.latest) row["latest"] = JsonBuilder::DemandDayValue(*item.latest);
        items.push_back(row);
    }
    json["items"] = items;
    return json.dump();
}

nlohmann::json JsonBuilder::Operations(const std::vector<Operation>& operations)
{
    auto result = nlohmann::json::array();
    for (const auto& operation : operations) {
        const auto item = OperationValue(operation);
        result.push_back(item);
    }
    return result;
}

TradeCommand JsonCodec::DecodeCommand(const std::string& body, CommandType type)
{
    const auto json = JsonInput::Object(body, 4);
    TradeCommand command;
    command.id = JsonInput::String(json, "id");
    command.pointId = JsonInput::Integer(json, "pointId");
    command.productId = JsonInput::String(json, "productId");
    command.quantity = JsonInput::Integer(json, "quantity");
    command.type = type;
    if (command.quantity > 2147483647) throw std::invalid_argument("Количество не должно превышать 2 147 483 647.");
    return command;
}

WithdrawalCommand JsonCodec::DecodeWithdrawal(const std::string& body)
{
    const auto json = JsonInput::Object(body, 3);
    WithdrawalCommand command;
    command.id = JsonInput::String(json, "id");
    command.pointId = JsonInput::Integer(json, "pointId");
    const auto amount = JsonInput::String(json, "amount");
    command.amount = Number(amount);
    return command;
}

PriceChangeCommand JsonCodec::DecodePrice(const std::string& body)
{
    const auto json = JsonInput::Object(body, 4);
    PriceChangeCommand command;
    command.id = JsonInput::String(json, "id");
    command.pointId = JsonInput::Integer(json, "pointId");
    command.productId = JsonInput::String(json, "productId");
    const auto amount = JsonInput::String(json, "retailPrice");
    command.retailPrice = Number(amount);
    return command;
}

EndDayCommand JsonCodec::DecodeEndDay(const std::string& body)
{
    const auto json = JsonInput::Object(body, 2);
    EndDayCommand command;
    command.id = JsonInput::String(json, "id");
    command.expectedDay = JsonInput::Integer(json, "expectedDay");
    return command;
}

std::string JsonCodec::State(const StateSnapshot& snapshot)
{
    auto json = JsonBuilder::State(snapshot.state);
    json["operations"] = JsonBuilder::Operations(snapshot.operations);
    json["journalEntries"] = JsonBuilder::JournalEntries(snapshot.journalEntries);
    return json.dump();
}

std::string JsonCodec::Operations(const std::vector<Operation>& operations)
{
    const auto json = JsonBuilder::Operations(operations);
    return json.dump();
}

std::string JsonCodec::Command(const CommandResponse& response)
{
    nlohmann::json result;
    result["accepted"] = response.result.accepted;
    result["code"] = response.result.code;
    result["message"] = response.result.message;
    result["operationId"] = std::to_string(response.result.operationId);
    auto ids = nlohmann::json::array();
    for (const auto id : response.result.operationIds) {
        const auto value = std::to_string(id);
        ids.push_back(value);
    }
    result["operationIds"] = ids;
    result["state"] = JsonBuilder::State(response.state);
    result["operations"] = JsonBuilder::Operations(response.operations);
    result["journalEntries"] = JsonBuilder::JournalEntries(response.journalEntries);
    return result.dump();
}

std::string JsonCodec::Error(const std::string& code, const std::string& message)
{
    nlohmann::json result;
    result["code"] = code;
    result["message"] = message;
    return result.dump();
}

nlohmann::json JsonBuilder::Page(std::int64_t page, std::int64_t total, std::int64_t pages, std::int64_t revision)
{
    nlohmann::json result;
    result["page"] = page;
    result["total"] = total;
    result["pages"] = pages;
    result["pageSize"] = 50;
    result["revision"] = std::to_string(revision);
    return result;
}

std::string JsonCodec::Products(const ProductPage& page)
{
    auto json = JsonBuilder::Page(page.page, page.total, page.pages, page.revision);
    auto items = nlohmann::json::array();
    for (const auto& product : page.items) {
        const auto item = JsonBuilder::ProductValue(product);
        items.push_back(item);
    }
    json["items"] = items;
    return json.dump();
}

std::string JsonCodec::Operations(const OperationPage& page)
{
    auto json = JsonBuilder::Page(page.page, page.total, page.pages, page.revision);
    json["items"] = JsonBuilder::Operations(page.items);
    return json.dump();
}

std::string JsonCodec::OperationDetails(const Operation& operation)
{
    const auto json = JsonBuilder::OperationValue(operation);
    return json.dump();
}

std::string JsonCodec::Report(const FinancialReport& report)
{
    nlohmann::json json;
    json["revision"] = std::to_string(report.revision);
    json["pointId"] = report.pointId;
    json["incomingTransfers"] = std::to_string(report.incomingTransfers);
    json["outgoingTransfers"] = std::to_string(report.outgoingTransfers);
    json["fromDay"] = report.fromDay;
    json["toDay"] = report.toDay;
    json["incomplete"] = report.incomplete;
    json["revenue"] = std::to_string(report.revenue);
    json["purchases"] = std::to_string(report.purchases);
    json["rent"] = std::to_string(report.rent);
    json["expansion"] = std::to_string(report.expansion);
    json["withdrawals"] = std::to_string(report.withdrawals);
    json["result"] = std::to_string(report.result);
    const auto walletChange = report.ending.wallet - report.beginning.wallet;
    json["walletChange"] = std::to_string(walletChange);
    json["beginning"] = JsonBuilder::State(report.beginning);
    json["ending"] = JsonBuilder::State(report.ending);
    return json.dump();
}

nlohmann::json JsonBuilder::Differences(const std::vector<Discrepancy>& differences)
{
    auto items = nlohmann::json::array();
    for (const auto& difference : differences) {
        nlohmann::json item;
        item["indicator"] = difference.indicator;
        item["message"] = difference.message;
        item["hasValues"] = difference.hasValues;
        item["productId"] = difference.productId;
        item["pointId"] = difference.pointId;
        item["operationId"] = std::to_string(difference.operationId);
        item["expected"] = std::to_string(difference.expected);
        item["actual"] = std::to_string(difference.actual);
        items.push_back(item);
    }
    return items;
}

std::string JsonCodec::Reconcile(const Reconciliation& result)
{
    nlohmann::json json;
    json["matched"] = result.matched;
    json["complete"] = result.complete;
    json["revision"] = std::to_string(result.revision);
    json["operations"] = result.operations;
    json["discrepancies"] = JsonBuilder::Differences(result.discrepancies);
    return json.dump();
}

std::string JsonCodec::StateChanged(std::int64_t revision)
{
    nlohmann::json json;
    json["code"] = "state_changed";
    json["message"] = "Состояние изменилось в другой вкладке. Обновите данные.";
    json["revision"] = std::to_string(revision);
    return json.dump();
}
}

namespace shop {
nlohmann::json JsonBuilder::JournalValue(const JournalEntry& entry)
{
    auto item = OperationValue(entry.operation);
    item.erase("debtBefore");
    item.erase("debtAfter");
    item.erase("debtDelta");
    auto ids = nlohmann::json::array();
    for (const auto id : entry.operationIds) {
        const auto text = std::to_string(id);
        ids.push_back(text);
    }
    item["operationIds"] = ids;
    item["sourceOperations"] = Operations(entry.sourceOperations);
    return item;
}

nlohmann::json JsonBuilder::JournalEntries(const std::vector<JournalEntry>& entries)
{
    auto items = nlohmann::json::array();
    for (const auto& entry : entries) {
        const auto item = JournalValue(entry);
        items.push_back(item);
    }
    return items;
}

std::string JsonCodec::Journal(const JournalPage& page)
{
    auto json = JsonBuilder::Page(page.page, page.total, page.pages, page.revision);
    json["items"] = JsonBuilder::JournalEntries(page.items);
    return json.dump();
}

std::string JsonCodec::JournalDetails(const JournalEntry& entry)
{
    const auto json = JsonBuilder::JournalValue(entry);
    return json.dump();
}
}

namespace shop {
DevelopmentCommand JsonCodec::DecodeDevelopment(const std::string& body, CommandType type)
{
    const std::size_t count = type == CommandType::Transfer ? 4 : 2;
    const auto json = JsonInput::Object(body, count);
    DevelopmentCommand command;
    command.type = type;
    command.id = JsonInput::String(json, "id");
    command.pointId = JsonInput::Integer(json, "pointId");
    if (type == CommandType::Transfer) {
        command.targetPointId = JsonInput::Integer(json, "targetPointId");
        const auto amount = JsonInput::String(json, "amount");
        command.amount = Number(amount);
    }
    return command;
}
}
