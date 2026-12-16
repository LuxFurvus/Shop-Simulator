#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace shop {
enum class CommandType { Supply, Sale };
enum class OperationType { Opening, Supply, Sale, Unfulfilled };

struct Product {
    std::string id;
    std::string name;
    std::int64_t purchasePrice = 0;
    std::int64_t retailPrice = 0;
    std::int64_t stock = 0;
};

struct DevelopmentPreview {
    std::string title;
    std::string description;
    std::vector<std::string> requirements;
};

struct GameState {
    std::int64_t pointId = 1;
    std::int64_t cash = 0;
    std::int64_t debt = 0;
    std::int64_t capacity = 100;
    std::int64_t day = 1;
    std::int64_t completedDays = 0;
    std::int64_t revenue = 0;
    std::int64_t revision = 0;
    std::vector<Product> products;
    std::vector<DevelopmentPreview> development;
};

struct TradeCommand {
    std::string id;
    CommandType type = CommandType::Supply;
    std::string productId;
    std::int64_t quantity = 0;
};

struct Operation {
    std::int64_t id = 0;
    std::int64_t day = 1;
    std::int64_t pointId = 1;
    OperationType type = OperationType::Opening;
    std::string source;
    std::string productId;
    std::string productName;
    std::int64_t quantity = 0;
    std::int64_t price = 0;
    std::int64_t total = 0;
    std::int64_t cashBefore = 0;
    std::int64_t cashAfter = 0;
    std::int64_t stockBefore = 0;
    std::int64_t stockAfter = 0;
    std::int64_t debtBefore = 0;
    std::int64_t debtAfter = 0;
    std::string reason;
};

struct TradeDecision {
    bool accepted = false;
    bool recordEvent = false;
    std::string code;
    std::string message;
    GameState state;
    std::int64_t price = 0;
    std::int64_t total = 0;
};

struct CommandResult {
    bool accepted = false;
    std::string code;
    std::string message;
    std::int64_t operationId = 0;
};

struct StoredCommand {
    TradeCommand command;
    CommandResult result;
};

struct CommandResponse {
    CommandResult result;
    GameState state;
    std::vector<Operation> operations;
};

struct StateSnapshot {
    GameState state;
    std::vector<Operation> operations;
};
}
