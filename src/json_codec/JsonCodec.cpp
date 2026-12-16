#include <shop/JsonCodec.h>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace shop {
class JsonBuilder {
private:
    static std::string OperationName(OperationType type);
public:
    static nlohmann::json State(const GameState& state);
    static nlohmann::json Operations(const std::vector<Operation>& operations);
};

std::string JsonBuilder::OperationName(OperationType type)
{
    switch (type) {
    case OperationType::Opening: return "opening";
    case OperationType::Supply: return "supply";
    case OperationType::Sale: return "sale";
    case OperationType::Unfulfilled: return "unfulfilled";
    }
    throw std::runtime_error("Некорректный тип операции в сохранении.");
}

nlohmann::json JsonBuilder::State(const GameState& state)
{
    nlohmann::json result;
    result["pointId"] = state.pointId;
    result["cash"] = std::to_string(state.cash);
    result["debt"] = std::to_string(state.debt);
    result["revenue"] = std::to_string(state.revenue);
    result["revision"] = std::to_string(state.revision);
    result["capacity"] = state.capacity;
    result["day"] = state.day;
    result["completedDays"] = state.completedDays;
    std::int64_t used = 0;
    auto products = nlohmann::json::array();
    for (const auto& product : state.products) {
        nlohmann::json item;
        item["id"] = product.id;
        item["name"] = product.name;
        item["purchasePrice"] = std::to_string(product.purchasePrice);
        item["retailPrice"] = std::to_string(product.retailPrice);
        item["stock"] = product.stock;
        used += product.stock;
        products.push_back(item);
    }
    result["used"] = used;
    result["products"] = products;
    auto development = nlohmann::json::array();
    for (const auto& stage : state.development) {
        nlohmann::json item;
        item["title"] = stage.title;
        item["description"] = stage.description;
        item["requirements"] = stage.requirements;
        development.push_back(item);
    }
    result["development"] = development;
    return result;
}

nlohmann::json JsonBuilder::Operations(const std::vector<Operation>& operations)
{
    auto result = nlohmann::json::array();
    for (const auto& operation : operations) {
        nlohmann::json item;
        item["id"] = std::to_string(operation.id);
        item["order"] = std::to_string(operation.id);
        item["day"] = operation.day;
        item["pointId"] = operation.pointId;
        item["type"] = OperationName(operation.type);
        item["source"] = operation.source;
        item["productId"] = operation.productId;
        item["productName"] = operation.productName;
        item["quantity"] = operation.quantity;
        item["price"] = std::to_string(operation.price);
        item["total"] = std::to_string(operation.total);
        item["cashBefore"] = std::to_string(operation.cashBefore);
        item["cashAfter"] = std::to_string(operation.cashAfter);
        item["stockBefore"] = operation.stockBefore;
        item["stockAfter"] = operation.stockAfter;
        item["debtBefore"] = std::to_string(operation.debtBefore);
        item["debtAfter"] = std::to_string(operation.debtAfter);
        item["reason"] = operation.reason;
        result.push_back(item);
    }
    return result;
}

TradeCommand JsonCodec::DecodeCommand(const std::string& body, CommandType type)
{
    try {
        const auto json = nlohmann::json::parse(body);
        const bool object = json.is_object();
        const auto size = json.size();
        if (!object || size != 3) {
            throw std::invalid_argument("Ожидаются только поля id, productId и quantity.");
        }
        const auto& id = json.at("id");
        const auto& product = json.at("productId");
        const auto& quantity = json.at("quantity");
        const bool idString = id.is_string();
        const bool productString = product.is_string();
        const bool integer = quantity.is_number_integer();
        if (!idString || !productString || !integer) {
            throw std::invalid_argument("Идентификаторы должны быть строками, количество — целым числом.");
        }
        const bool positive = quantity > 0;
        const bool bounded = quantity <= 2147483647;
        if (!positive || !bounded) {
            throw std::invalid_argument("Количество должно быть целым числом от 1 до 2 147 483 647.");
        }
        TradeCommand command;
        command.id = id.get<std::string>();
        command.productId = product.get<std::string>();
        command.quantity = quantity.get<std::int64_t>();
        command.type = type;
        return command;
    } catch (const nlohmann::json::exception&) {
        throw std::invalid_argument("Некорректный JSON или отсутствуют обязательные поля команды.");
    }
}

std::string JsonCodec::State(const StateSnapshot& snapshot)
{
    auto json = JsonBuilder::State(snapshot.state);
    json["operations"] = JsonBuilder::Operations(snapshot.operations);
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
    result["state"] = JsonBuilder::State(response.state);
    result["operations"] = JsonBuilder::Operations(response.operations);
    return result.dump();
}

std::string JsonCodec::Error(const std::string& code, const std::string& message)
{
    nlohmann::json result;
    result["code"] = code;
    result["message"] = message;
    return result.dump();
}
}
