#pragma once
#include <shop/Contracts.h>

namespace shop {
class JsonCodec {
public:
    static TradeCommand DecodeCommand(const std::string& body, CommandType type);
    static std::string State(const StateSnapshot& snapshot);
    static std::string Operations(const std::vector<Operation>& operations);
    static std::string Command(const CommandResponse& response);
    static std::string Error(const std::string& code, const std::string& message);
};
}
