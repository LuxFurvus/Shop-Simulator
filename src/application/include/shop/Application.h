#pragma once
#include <shop/Contracts.h>
#include <shop/IStorage.h>
#include <mutex>

namespace shop {
class Application {
private:
    IStorage& storage_;
    std::mutex mutex_;
    bool stopping_ = false;
private:
    CommandResponse ExecuteLocked(const TradeCommand& command);
    static void AddDevelopmentPreview(GameState& state);
public:
    explicit Application(IStorage& storage);
    StateSnapshot State();
    std::vector<Operation> Operations();
    CommandResponse Execute(const TradeCommand& command);
    void RequestStop();
};
}
