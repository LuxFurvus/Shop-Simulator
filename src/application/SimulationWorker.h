#pragma once
#include <shop/IStorage.h>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace shop {
class SimulationWorker {
private:
    IStorage& storage_;
    std::mutex& writerMutex_;
    mutable std::mutex mutex_;
    std::mutex shutdownMutex_;
    std::condition_variable changed_;
    std::thread thread_;
    std::optional<SimulationJob> job_;
    bool active_ = false;
    bool cancel_ = false;
    bool closing_ = false;
private:
    void Run();
    void Process();
    void Finish(SimulationJob job, JobStatus status, const std::string& error);
    static void Validate(const Command& command);
    static bool Same(const Command& left, const Command& right);
public:
    SimulationWorker(IStorage& storage, std::mutex& writerMutex);
    ~SimulationWorker();
    bool Active() const;
    SimulationJob Start(const Command& command);
    std::optional<SimulationJob> Current();
    std::optional<SimulationJob> Find(const std::string& id);
    SimulationJob Stop(const std::string& id);
    void RequestShutdown();
    void Shutdown();
};
}
