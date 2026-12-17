#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace shop {
enum class CommandType { Supply, Sale, Withdraw, Price, EndDay, Automation, Simulation, Upgrade, OpenPoint, Transfer, Adaptation, ResetAdaptation };
enum class OperationType { Opening, Supply, Sale, Unfulfilled, Withdrawal, PriceChange, RentAccrued, DebtPayment, DayClosed, AutoSupplyRejected, AutomationRuleChanged, PointUpgraded, ExpansionExpense, PointOpened, TransferOut, TransferIn, NetworkStageChanged, NetworkDayClosed };

struct AutomationRule {
    std::int64_t pointId = 1;
    std::string productId;
    bool enabled = false;
    std::int64_t threshold = 0;
    std::int64_t target = 0;
};

struct RandomState { std::string algorithm; std::string engine; };
struct CustomerBatch { std::vector<std::string> products; RandomState random; };
struct AutomationCommand { std::string id; AutomationRule rule; };
struct SimulationCommand { std::string id; std::int64_t expectedDay = 0; std::int64_t days = 0; };
enum class JobStatus { Queued, Running, Stopping, Completed, Cancelled, Interrupted, Failed };

struct SimulationJob {
    std::string id;
    std::int64_t startDay = 1;
    std::int64_t requestedDays = 0;
    std::int64_t completedDays = 0;
    JobStatus status = JobStatus::Queued;
    std::string error;
};

struct Product {
    std::string id;
    std::string name;
    std::int64_t purchasePrice = 0;
    std::int64_t retailPrice = 0;
    std::int64_t stock = 0;
};

struct DemandParameters {
    double average = 10.0;
    double coefficient = 1.0;
    std::int64_t suitableDays = 0;
    std::int64_t lastDay = 0;
};

struct DemandWeight {
    std::string productId;
    double weight = 1.0;
    double probability = 0.0;
    double expectedRequests = 0.0;
};

struct DemandDay {
    std::int64_t day = 0;
    std::int64_t pointId = 0;
    std::string productId;
    std::string productName;
    bool enabled = false;
    std::string algorithm;
    std::int64_t manualSales = 0;
    std::int64_t simulatedSales = 0;
    std::int64_t sales = 0;
    std::int64_t requests = 0;
    std::int64_t startingStock = 0;
    std::int64_t exhaustedOperationId = 0;
    bool suitable = false;
    std::string reason;
    DemandWeight applied;
    DemandParameters before;
    DemandParameters after;
};

struct DemandItem {
    std::int64_t pointId = 0;
    std::string productId;
    std::string productName;
    DemandParameters parameters;
    DemandWeight next;
    std::optional<DemandDay> latest;
};

struct AdaptationSnapshot {
    bool enabled = false;
    std::int64_t revision = 0;
    std::int64_t pointId = 0;
    std::vector<DemandItem> items;
};

struct AdaptationCommand {
    std::string id;
    std::int64_t pointId = 1;
    bool enabled = false;
    bool reset = false;
};

enum class DevelopmentStage { Kiosk, Store, Network };

struct DevelopmentCondition {
    std::string code;
    std::int64_t current = 0;
    std::int64_t required = 0;
    bool fulfilled = false;
    std::string message;
};

struct PointState {
    std::int64_t id = 1;
    std::string name;
    std::int64_t openedDay = 1;
    std::int64_t cash = 0;
    std::int64_t capacity = 100;
    std::int64_t rent = 5000;
    std::int64_t revenue = 0;
    std::vector<Product> products;
    std::vector<AutomationRule> rules;
};

struct DevelopmentPreview {
    std::string title;
    std::string description;
    std::vector<std::string> requirements;
    std::vector<DevelopmentCondition> conditions;
    bool available = false;
    std::int64_t cost = 0;
    std::int64_t transfer = 0;
    std::string action;
};

// Shared game data and an explicitly selected point projection for business facades.
// Only points owns point balances; the projection is committed through StateModel.
struct GameState {
    DevelopmentStage stage = DevelopmentStage::Kiosk;
    std::vector<PointState> points;
    std::string pointName;
    std::int64_t openedDay = 1;
    std::int64_t rent = 5000;
    std::int64_t pointId = 1;
    std::int64_t cash = 0;
    std::int64_t wallet = 0;
    std::int64_t capacity = 100;
    std::int64_t day = 1;
    std::int64_t completedDays = 0;
    std::int64_t revenue = 0;
    std::int64_t revision = 0;
    std::vector<Product> products;
    std::vector<AutomationRule> rules;
    std::vector<DevelopmentPreview> development;
};

struct TradeCommand {
    std::int64_t pointId = 1;
    std::string id;
    CommandType type = CommandType::Supply;
    std::string productId;
    std::int64_t quantity = 0;
};

struct WithdrawalCommand { std::int64_t pointId = 1; std::string id; std::int64_t amount = 0; };
struct PriceChangeCommand { std::int64_t pointId = 1; std::string id; std::string productId; std::int64_t retailPrice = 0; };
struct EndDayCommand { std::string id; std::int64_t expectedDay = 0; };

struct DevelopmentCommand {
    std::string id;
    CommandType type = CommandType::Upgrade;
    std::int64_t pointId = 0;
    std::int64_t targetPointId = 0;
    std::int64_t amount = 0;
};

struct Command {
    std::int64_t targetPointId = 0;
    std::string id;
    CommandType type = CommandType::Supply;
    std::string productId;
    std::int64_t quantity = 0;
    std::int64_t amount = 0;
    std::int64_t expectedDay = 0;
    std::int64_t pointId = 1;
    bool enabled = false;
};

struct Operation {
    std::int64_t relatedPointId = 0;
    std::string transferId;
    std::int64_t capacityBefore = 0;
    std::int64_t capacityAfter = 0;
    std::int64_t rentBefore = 0;
    std::int64_t rentAfter = 0;
    DevelopmentStage stageBefore = DevelopmentStage::Kiosk;
    DevelopmentStage stageAfter = DevelopmentStage::Kiosk;
    int modelVersion = 5;
    std::int64_t id = 0;
    std::int64_t day = 1;
    std::int64_t pointId = 1;
    OperationType type = OperationType::Opening;
    std::string source;
    std::string commandId;
    std::string productId;
    std::string productName;
    std::int64_t quantity = 0;
    std::int64_t price = 0;
    std::int64_t total = 0;
    std::int64_t cashBefore = 0;
    std::int64_t cashAfter = 0;
    std::int64_t stockBefore = 0;
    std::int64_t stockAfter = 0;
    // Original version-2 balances for immutable historical events only.
    std::int64_t debtBefore = 0;
    std::int64_t debtAfter = 0;
    std::int64_t walletBefore = 0;
    std::int64_t walletAfter = 0;
    std::int64_t priceBefore = 0;
    std::int64_t priceAfter = 0;
    std::int64_t cashDelta = 0;
    std::int64_t debtDelta = 0;
    std::int64_t walletDelta = 0;
    std::int64_t nextDay = 0;
    bool hasProductLine = false;
    bool hasPriceChange = false;
    std::string priceProductId;
    std::string reason;
    bool hasRuleChange = false;
    AutomationRule ruleBefore;
    AutomationRule ruleAfter;
};

struct NetworkDecision {
    bool accepted = false;
    std::string code;
    std::string message;
    GameState state;
    std::vector<Operation> operations;
};

struct DaySummary {
    std::vector<DemandDay> adaptation;
    std::int64_t expansion = 0;
    std::int64_t day = 1;
    std::int64_t pointId = 1;
    std::int64_t requests = 0;
    std::int64_t purchasesCount = 0;
    std::int64_t unfulfilled = 0;
    std::int64_t revenue = 0;
    std::int64_t purchases = 0;
    std::int64_t rent = 0;
    std::int64_t result = 0;
    std::int64_t cash = 0;
    std::int64_t wallet = 0;
    std::vector<Product> products;
    std::vector<Operation> automation;
};

struct AutomationSnapshot {
    std::int64_t revision = 0;
    std::vector<AutomationRule> rules;
    std::vector<Operation> attempts;
};

// Presentation of one action; raw events remain available for audit.
struct JournalEntry {
    Operation operation;
    std::vector<std::int64_t> operationIds;
    std::vector<Operation> sourceOperations;
};

struct JournalPage {
    std::vector<JournalEntry> items;
    std::int64_t page = 1;
    std::int64_t total = 0;
    std::int64_t pages = 0;
    std::int64_t revision = 0;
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
    std::vector<std::int64_t> operationIds;
};

struct StoredCommand {
    Command command;
    CommandResult result;
};

struct CommandResponse {
    CommandResult result;
    GameState state;
    std::vector<Operation> operations;
    std::vector<JournalEntry> journalEntries;
};

struct StateSnapshot {
    GameState state;
    std::vector<Operation> operations;
    std::vector<JournalEntry> journalEntries;
};

struct TableQuery {
    std::string search;
    std::string availability = "all";
    std::string productId;
    std::string source;
    std::string sort;
    bool descending = false;
    std::int64_t page = 1;
    std::int64_t fromDay = 0;
    std::int64_t toDay = 0;
    std::int64_t pointId = 0;
    int type = -1;
    std::optional<std::int64_t> expectedRevision;
};

struct ProductPage {
    std::vector<Product> items;
    std::int64_t page = 1;
    std::int64_t total = 0;
    std::int64_t pages = 0;
    std::int64_t revision = 0;
};

struct OperationPage {
    std::vector<Operation> items;
    std::int64_t page = 1;
    std::int64_t total = 0;
    std::int64_t pages = 0;
    std::int64_t revision = 0;
};

struct Discrepancy {
    std::int64_t pointId = 0;
    std::string indicator;
    std::string message;
    bool hasValues = true;
    std::string productId;
    std::int64_t operationId = 0;
    std::int64_t expected = 0;
    std::int64_t actual = 0;
};

struct ReplayState {
    std::vector<Operation> pendingTransfers;
    std::vector<std::int64_t> closedPoints;
    std::string dayCommandId;
    std::int64_t openingSource = 0;
    std::string openingCommandId;
    std::int64_t openingStep = 0;
    // Compatibility cursor, never a balance in current GameState.
    std::int64_t legacyDebt = 0;
    int modelVersion = 2;
    GameState state;
    bool complete = true;
    bool openingSeen = false;
    bool rentAccrued = false;
    bool debtPaid = false;
    std::string closingCommandId;
    std::int64_t lastId = 0;
    std::vector<Discrepancy> discrepancies;
};

struct FinancialReport {
    std::int64_t pointId = 0;
    std::int64_t incomingTransfers = 0;
    std::int64_t outgoingTransfers = 0;
    std::int64_t revision = 0;
    std::int64_t fromDay = 1;
    std::int64_t toDay = 1;
    bool incomplete = false;
    std::int64_t revenue = 0;
    std::int64_t purchases = 0;
    std::int64_t rent = 0;
    std::int64_t expansion = 0;
    std::int64_t withdrawals = 0;
    std::int64_t result = 0;
    GameState beginning;
    GameState ending;
};

struct Reconciliation {
    bool matched = false;
    bool complete = true;
    std::int64_t revision = 0;
    std::int64_t operations = 0;
    std::vector<Discrepancy> discrepancies;
};
}
