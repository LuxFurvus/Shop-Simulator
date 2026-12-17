#pragma once
#include <shop/Contracts.h>

namespace shop {
class JsonCodec {
public:
    static AdaptationCommand DecodeAdaptation(const std::string& body, bool reset);
    static std::string Adaptation(const AdaptationSnapshot& snapshot);
    static DevelopmentCommand DecodeDevelopment(const std::string& body, CommandType type);
    static TradeCommand DecodeCommand(const std::string& body, CommandType type);
    static WithdrawalCommand DecodeWithdrawal(const std::string& body);
    static PriceChangeCommand DecodePrice(const std::string& body);
    static EndDayCommand DecodeEndDay(const std::string& body);
    static AutomationCommand DecodeAutomation(const std::string& body);
    static SimulationCommand DecodeSimulation(const std::string& body);
    static std::string Job(const std::optional<SimulationJob>& job);
    static std::string Automation(const AutomationSnapshot& snapshot);
    static std::string Summary(const DaySummary& summary);
    static std::int64_t Number(const std::string& text);
    static int OperationTypeIndex(const std::string& name);
    static std::string State(const StateSnapshot& snapshot);
    static std::string Operations(const std::vector<Operation>& operations);
    static std::string Command(const CommandResponse& response);
    static std::string Error(const std::string& code, const std::string& message);
    static std::string Products(const ProductPage& page);
    static std::string Operations(const OperationPage& page);
    static std::string OperationDetails(const Operation& operation);
    static std::string Journal(const JournalPage& page);
    static std::string JournalDetails(const JournalEntry& entry);
    static std::string Report(const FinancialReport& report);
    static std::string Reconcile(const Reconciliation& result);
    static std::string StateChanged(std::int64_t revision);
};
}
