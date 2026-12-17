#include "SimulationWorker.h"
#include "DayProcessor.h"
#include <shop/CommandRejected.h>
#include <chrono>
#include <limits>

namespace shop {
SimulationWorker::SimulationWorker(IStorage& storage, std::mutex& writerMutex)
    : storage_(storage), writerMutex_(writerMutex)
{
    storage_.Begin();
    try {
        storage_.InterruptJobs();
        job_ = storage_.LatestJob();
        storage_.Commit();
    } catch (...) { storage_.Rollback(); throw; }
    thread_ = std::thread([this] { Run(); });
}

SimulationWorker::~SimulationWorker() { Shutdown(); }

bool SimulationWorker::Active() const
{
    const std::lock_guard lock(mutex_);
    return active_;
}

void SimulationWorker::Validate(const Command& command)
{
    const auto length = command.id.size();
    const auto invalid = command.id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-");
    if (length < 16 || length > 80 || invalid != std::string::npos) throw std::invalid_argument("Некорректный идентификатор команды.");
    if (command.quantity < 1 || command.quantity > 365 || command.expectedDay < 1) throw std::invalid_argument("Выберите от 1 до 365 дней и актуальный игровой день.");
}

bool SimulationWorker::Same(const Command& left, const Command& right)
{
    const bool legacyDay = left.type == CommandType::EndDay && right.type == CommandType::EndDay && left.quantity == 0 && right.quantity == 1;
    const bool quantityMatches = left.quantity == right.quantity || legacyDay;
    return left.type == right.type && quantityMatches && left.expectedDay == right.expectedDay && left.productId == right.productId && left.amount == right.amount && left.pointId == right.pointId && left.enabled == right.enabled;
}

SimulationJob SimulationWorker::Start(const Command& command)
{
    Validate(command);
    const std::lock_guard writer(writerMutex_);
    const std::lock_guard lock(mutex_);
    if (closing_) throw CommandRejected("stopping", 409, "Приложение завершает работу.");
    storage_.Begin();
    try {
        if (job_ && !active_) storage_.SaveJob(*job_);
        const auto previous = storage_.FindCommand(command.id);
        if (previous) {
            const bool same = Same(previous->command, command);
            if (!same) throw CommandRejected("command_conflict", 409, "Идентификатор уже использован для другого действия.");
            if (!previous->result.accepted) throw CommandRejected(previous->result.code, 409, previous->result.message);
            const auto original = storage_.FindJob(command.id);
            if (!original) throw std::runtime_error("Не найдены данные ранее принятого задания.");
            storage_.Commit();
            if (job_ && job_->id == command.id) return *job_;
            return *original;
        }
        if (active_) throw CommandRejected("simulation_busy", 409, "Уже выполняется расчёт дней. Остановите его или дождитесь завершения.");
        const auto state = storage_.LoadState();
        if (state.day != command.expectedDay) throw CommandRejected("stale_day", 409, "Этот день уже завершён. Обновите состояние.");
        const auto maximum = (std::numeric_limits<std::int64_t>::max)();
        if (state.day > maximum - command.quantity) throw std::invalid_argument("Число дней превышает допустимый предел.");
        SimulationJob job;
        job.id = command.id;
        job.startDay = state.day;
        job.requestedDays = command.quantity;
        StoredCommand stored;
        stored.command = command;
        stored.result.accepted = true;
        stored.result.code = "job_accepted";
        stored.result.message = "Расчёт дней принят.";
        storage_.SaveCommand(stored);
        storage_.SaveJob(job);
        storage_.Commit();
        job_ = job;
        cancel_ = false;
        active_ = true;
        changed_.notify_all();
        return job;
    } catch (...) { storage_.Rollback(); throw; }
}

std::optional<SimulationJob> SimulationWorker::Current()
{
    const std::lock_guard lock(mutex_);
    return job_;
}

std::optional<SimulationJob> SimulationWorker::Find(const std::string& id)
{
    {
        const std::lock_guard lock(mutex_);
        if (job_ && job_->id == id) return job_;
    }
    auto reader = storage_.OpenReadSession();
    reader->BeginRead();
    try {
        const auto job = reader->FindJob(id);
        reader->Rollback();
        return job;
    } catch (...) { reader->Rollback(); throw; }
}

SimulationJob SimulationWorker::Stop(const std::string& id)
{
    {
        const std::lock_guard lock(mutex_);
        if (job_ && job_->id == id) {
            if (active_) {
                cancel_ = true;
                job_->status = JobStatus::Stopping;
                changed_.notify_all();
            }
            return *job_;
        }
    }
    const auto stored = Find(id);
    if (!stored) throw CommandRejected("not_found", 404, "Задание не найдено.");
    return *stored;
}

void SimulationWorker::Finish(SimulationJob job, JobStatus status, const std::string& error)
{
    job.status = status;
    job.error = error;
    try {
        storage_.Begin();
        const auto stored = storage_.FindJob(job.id);
        if (stored && stored->completedDays > job.completedDays) job.completedDays = stored->completedDays;
        storage_.SaveJob(job);
        storage_.Commit();
    } catch (...) {
        storage_.Rollback();
        job.status = JobStatus::Failed;
        job.error += " Не удалось сохранить итоговый статус задания. После перезапуска пакет будет отмечен прерванным.";
    }
    const std::lock_guard lock(mutex_);
    job_ = job;
    active_ = false;
}

void SimulationWorker::Process()
{
    const std::lock_guard writer(writerMutex_);
    SimulationJob job;
    bool cancelled = false;
    {
        const std::lock_guard lock(mutex_);
        job = *job_;
        cancelled = cancel_ || closing_;
        if (!cancelled) {
            job.status = JobStatus::Running;
            job_->status = JobStatus::Running;
        }
    }
    if (cancelled) {
        Finish(job, JobStatus::Cancelled, "Пакет остановлен между днями.");
        return;
    }
    try {
        auto progress = DayProcessor::Run(storage_, job);
        const std::lock_guard lock(mutex_);
        active_ = progress.status != JobStatus::Completed;
        if (active_ && cancel_) progress.status = JobStatus::Stopping;
        job_ = progress;
    } catch (const std::exception& error) {
        const std::string message = error.what();
        Finish(job, JobStatus::Failed, message);
    } catch (...) {
        Finish(job, JobStatus::Failed, "Не удалось рассчитать день. Изменения этого дня отменены.");
    }
}

void SimulationWorker::Run()
{
    while (true) {
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return active_ || closing_; });
            if (closing_ && !active_) return;
        }
        Process();
        std::unique_lock lock(mutex_);
        if (active_) {
            const std::chrono::milliseconds interval(100);
            changed_.wait_for(lock, interval, [this] { return cancel_ || closing_; });
        }
    }
}

void SimulationWorker::RequestShutdown()
{
    const std::lock_guard lock(mutex_);
    closing_ = true;
    cancel_ = true;
    changed_.notify_all();
}

void SimulationWorker::Shutdown()
{
    const std::lock_guard shutdown(shutdownMutex_);
    RequestShutdown();
    const bool joinable = thread_.joinable();
    if (joinable) thread_.join();
}
}
