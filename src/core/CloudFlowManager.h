// CloudFlow - Core domain manager
//
// Owns the four hand written data structures, the three simulated workers and
// the business rules of the whole application. Intentionally free of any HTTP
// or JSON code so it can be unit tested directly.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/Worker.h"
#include "models/Job.h"
#include "structures/HashTable.h"
#include "structures/JobHistory.h"
#include "structures/JobQueue.h"
#include "structures/MaxHeap.h"

namespace cloudflow {

// Outcome of an operation that can legitimately fail.
struct Result {
    bool ok = true;
    std::string code;
    std::string message;

    static Result success() { return Result{}; }
    static Result failure(std::string errorCode, std::string errorMessage) {
        Result r;
        r.ok = false;
        r.code = std::move(errorCode);
        r.message = std::move(errorMessage);
        return r;
    }
};

// One execution tick report.
struct TickOutcome {
    int tick = 0;
    std::vector<Job*> completed;
    std::vector<std::pair<std::string, Job*>> stillRunning;  // workerID, job
};

class CloudFlowManager {
public:
    static constexpr int kWorkerCount = 3;
    static constexpr int kMinPriority = 1;
    static constexpr int kMaxPriority = 10;
    static constexpr int kMinExecutionTime = 1;
    static constexpr int kMaxExecutionTime = 60;
    static constexpr std::size_t kMaxIdLength = 32;
    static constexpr std::size_t kMaxDescriptionLength = 120;

    CloudFlowManager();

    // ---- mutations -----------------------------------------------------
    Result submitJob(const std::string& jobID,
                     const std::string& userID,
                     const std::string& description,
                     int priority,
                     int executionTime,
                     Job** created = nullptr);
    Result transferIncomingToScheduler(int* transferred = nullptr);
    Result scheduleNextJob(Job** scheduled = nullptr, std::string* workerID = nullptr);
    Result updatePriority(const std::string& jobID, int newPriority);
    Result failJob(const std::string& jobID, Job** failed = nullptr);
    TickOutcome advanceTick();
    void reset();
    void loadDemoScenario();

    // ---- queries -------------------------------------------------------
    Job* findJob(const std::string& jobID) const;
    Job* findJobInHistory(const std::string& jobID) const;
    std::vector<Job*> allJobs() const;
    std::vector<Job*> incomingJobs() const;
    std::vector<Job*> scheduledJobs() const;
    std::vector<Job*> extractionOrder() const;
    std::vector<Job*> historyJobs() const;
    Worker* workerForJob(const std::string& jobID);
    const Worker* workerForJob(const std::string& jobID) const;
    int availableWorkerCount() const;

    int countByStatus(JobStatus status) const;
    int totalJobs() const { return registry_.count(); }
    int tickCount() const { return tickCounter_; }

    const std::array<Worker, kWorkerCount>& workers() const { return workers_; }
    const HashTable& registry() const { return registry_; }
    const JobQueue& queue() const { return queue_; }
    const MaxHeap& heap() const { return heap_; }
    const JobHistory& history() const { return history_; }

private:
    static Result validateJobInput(const std::string& jobID,
                                   const std::string& userID,
                                   const std::string& description,
                                   int priority,
                                   int executionTime);
    Worker* firstAvailableWorker();

    HashTable registry_;   // owns every Job object
    JobQueue queue_;       // non-owning pointers, FIFO arrival order
    MaxHeap heap_;         // non-owning pointers, priority order
    JobHistory history_;   // non-owning pointers, completion order
    std::array<Worker, kWorkerCount> workers_;
    std::uint64_t sequenceCounter_ = 0;
    int tickCounter_ = 0;
};

// Trim ASCII whitespace from both ends (handy for request payloads).
std::string trim(const std::string& value);

}  // namespace cloudflow
