#include "core/CloudFlowManager.h"

#include <cctype>

namespace cloudflow {

namespace {

bool isAllowedIdChar(char ch) {
    const unsigned char c = static_cast<unsigned char>(ch);
    return std::isalnum(c) != 0 || ch == '-' || ch == '_' || ch == '.' || ch == ':';
}

}  // namespace

std::string trim(const std::string& value) {
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) --end;
    return value.substr(begin, end - begin);
}

CloudFlowManager::CloudFlowManager()
    : registry_(),
      queue_(),
      heap_(),
      history_(),
      workers_{{Worker("W1"), Worker("W2"), Worker("W3")}} {}

Result CloudFlowManager::validateJobInput(const std::string& jobID,
                                          const std::string& userID,
                                          const std::string& description,
                                          int priority,
                                          int executionTime) {
    if (jobID.empty()) {
        return Result::failure("INVALID_JOB_ID", "Job ID is required.");
    }
    if (jobID.size() > kMaxIdLength) {
        return Result::failure("INVALID_JOB_ID", "Job ID must be at most 32 characters.");
    }
    for (char ch : jobID) {
        if (!isAllowedIdChar(ch)) {
            return Result::failure("INVALID_JOB_ID",
                                   "Job ID may only contain letters, digits, '-', '_', '.' or ':'.");
        }
    }
    if (userID.empty()) {
        return Result::failure("INVALID_USER_ID", "User ID is required.");
    }
    if (userID.size() > kMaxIdLength) {
        return Result::failure("INVALID_USER_ID", "User ID must be at most 32 characters.");
    }
    if (description.empty()) {
        return Result::failure("INVALID_DESCRIPTION", "Description is required.");
    }
    if (description.size() > kMaxDescriptionLength) {
        return Result::failure("INVALID_DESCRIPTION", "Description must be at most 120 characters.");
    }
    if (priority < kMinPriority || priority > kMaxPriority) {
        return Result::failure("INVALID_PRIORITY", "Priority must be between 1 and 10.");
    }
    if (executionTime < kMinExecutionTime || executionTime > kMaxExecutionTime) {
        return Result::failure("INVALID_EXECUTION_TIME",
                               "Execution time must be between 1 and 60 ticks.");
    }
    return Result::success();
}

Result CloudFlowManager::submitJob(const std::string& rawJobID,
                                   const std::string& rawUserID,
                                   const std::string& rawDescription,
                                   int priority,
                                   int executionTime,
                                   Job** created) {
    if (created != nullptr) *created = nullptr;

    const std::string jobID = trim(rawJobID);
    const std::string userID = trim(rawUserID);
    const std::string description = trim(rawDescription);

    Result validation = validateJobInput(jobID, userID, description, priority, executionTime);
    if (!validation.ok) return validation;

    if (registry_.contains(jobID)) {
        return Result::failure("DUPLICATE_JOB_ID", "Job ID '" + jobID + "' already exists.");
    }
    if (queue_.isFull()) {
        return Result::failure("QUEUE_FULL",
                               "The incoming queue is full. Transfer jobs to the scheduler first.");
    }

    Job draft(jobID, userID, description, priority, executionTime, ++sequenceCounter_);
    draft.status = JobStatus::WAITING;

    Job* stored = registry_.insert(draft);  // the hash table takes ownership of the copy
    if (stored == nullptr) {
        return Result::failure("DUPLICATE_JOB_ID", "Job ID '" + jobID + "' already exists.");
    }

    stored->status = JobStatus::WAITING;
    if (!queue_.enqueue(stored)) {
        registry_.remove(jobID);  // roll back, keeps registry and queue consistent
        return Result::failure("QUEUE_FULL",
                               "The incoming queue is full. Transfer jobs to the scheduler first.");
    }

    if (created != nullptr) *created = stored;
    return Result::success();
}

Result CloudFlowManager::transferIncomingToScheduler(int* transferred) {
    int moved = 0;
    while (!queue_.isEmpty()) {
        Job* job = queue_.dequeue();
        if (job == nullptr) break;
        job->status = JobStatus::SCHEDULED;
        heap_.insert(job);
        ++moved;
    }
    if (transferred != nullptr) *transferred = moved;
    return Result::success();
}

Worker* CloudFlowManager::firstAvailableWorker() {
    for (auto& worker : workers_) {
        if (worker.isAvailable()) return &worker;
    }
    return nullptr;
}

Result CloudFlowManager::scheduleNextJob(Job** scheduled, std::string* workerID) {
    if (scheduled != nullptr) *scheduled = nullptr;
    if (workerID != nullptr) workerID->clear();

    if (heap_.isEmpty()) {
        return Result::failure("HEAP_EMPTY",
                               "The priority scheduler is empty. Transfer incoming jobs first.");
    }

    Worker* worker = firstAvailableWorker();
    if (worker == nullptr) {
        return Result::failure("NO_AVAILABLE_WORKER",
                               "All workers are busy. Advance execution or fail a running job.");
    }

    Job* job = heap_.extractMax();
    if (job == nullptr) {
        return Result::failure("HEAP_EMPTY",
                               "The priority scheduler is empty. Transfer incoming jobs first.");
    }

    if (job->remainingTime <= 0) job->remainingTime = job->executionTime;
    job->status = JobStatus::RUNNING;
    worker->assign(job);

    if (scheduled != nullptr) *scheduled = job;
    if (workerID != nullptr) *workerID = worker->id();
    return Result::success();
}

Result CloudFlowManager::updatePriority(const std::string& jobID, int newPriority) {
    if (newPriority < kMinPriority || newPriority > kMaxPriority) {
        return Result::failure("INVALID_PRIORITY", "Priority must be between 1 and 10.");
    }

    Job* job = registry_.search(jobID);
    if (job == nullptr) {
        return Result::failure("JOB_NOT_FOUND", "Job '" + jobID + "' does not exist.");
    }
    if (job->isTerminal()) {
        return Result::failure("INVALID_STATE",
                               "Job '" + jobID + "' already finished and cannot be re-prioritised.");
    }

    if (job->status == JobStatus::SCHEDULED) {
        // updatePriority() sets the value and restores the heap property.
        if (!heap_.updatePriority(jobID, newPriority)) {
            job->priority = newPriority;
        }
    } else {
        // WAITING / RUNNING / SUBMITTED jobs are not in the heap yet.
        job->priority = newPriority;
    }
    return Result::success();
}

Result CloudFlowManager::failJob(const std::string& jobID, Job** failed) {
    if (failed != nullptr) *failed = nullptr;

    Job* job = registry_.search(jobID);
    if (job == nullptr) {
        return Result::failure("JOB_NOT_FOUND", "Job '" + jobID + "' does not exist.");
    }
    if (job->status != JobStatus::RUNNING) {
        return Result::failure("INVALID_STATE",
                               "Only a running job can be marked as failed (current status: " +
                                   std::string(toString(job->status)) + ").");
    }
    if (history_.search(jobID) != nullptr) {
        return Result::failure("INVALID_STATE", "Job '" + jobID + "' is already in history.");
    }

    Worker* worker = workerForJob(jobID);
    if (worker != nullptr) worker->release();

    job->status = JobStatus::FAILED;
    history_.append(job);

    if (failed != nullptr) *failed = job;
    return Result::success();
}

TickOutcome CloudFlowManager::advanceTick() {
    TickOutcome outcome;
    outcome.tick = ++tickCounter_;

    for (auto& worker : workers_) {
        if (!worker.isBusy()) continue;
        Job* job = worker.currentJob();
        if (job == nullptr) {
            worker.release();
            continue;
        }
        if (worker.advanceTick()) {
            job->status = JobStatus::COMPLETED;
            history_.append(job);
            outcome.completed.push_back(job);
            worker.release();
        } else {
            outcome.stillRunning.emplace_back(worker.id(), job);
        }
    }
    return outcome;
}

void CloudFlowManager::reset() {
    for (auto& worker : workers_) {
        worker.release();
    }
    queue_.clear();
    heap_.clear();
    history_.clear();
    registry_.clear();
    sequenceCounter_ = 0;
    tickCounter_ = 0;
}

void CloudFlowManager::loadDemoScenario() {
    reset();

    // Seed initial batch -> transfer -> schedule -> advance ticks so every
    // data structure (history, workers, max heap, queue, hash table) is live.
    submitJob("J101", "ops-team", "Log Compaction", 10, 1);
    submitJob("J102", "ml-eng", "Model Checkpoint", 9, 2);
    submitJob("J103", "data-eng", "ETL Nightly Sync", 8, 4);
    submitJob("J104", "sec-ops", "TLS Cert Rotation", 7, 3);
    transferIncomingToScheduler();

    // Schedule top 3 (J101, J102, J103) onto W1, W2, W3.
    scheduleNextJob();
    scheduleNextJob();
    scheduleNextJob();

    // Fail J102 to populate FAILED history, then advance 1 tick so J101 completes
    // and J103 moves to 25% progress, freeing W1 & W2.
    failJob("J102");
    advanceTick();

    // Add more jobs to populate the Max Heap tree and leave 2 waiting in the FIFO queue.
    // AUTH-3 and API-9 intentionally collide with J105 and J109 to demonstrate separate chaining.
    submitJob("J105", "billing", "Invoice PDF Batch", 9, 3);
    submitJob("AUTH-3", "sec-ops", "OAuth Key Audit", 6, 5);
    submitJob("J107", "media-cdn", "Video Transcode 4K", 4, 4);
    submitJob("J108", "search-idx", "Vector Re-index", 8, 2);
    transferIncomingToScheduler();

    // Put J105 onto W1 so 2 workers are busy (J105 on W1, J103 on W3) and W2 is idle.
    scheduleNextJob();

    // Enqueue 2 incoming jobs in the circular FIFO queue.
    submitJob("J109", "devops", "Artifact Cleanup", 3, 2);
    submitJob("API-9", "ml-eng", "Embedding Refresh", 7, 3);
}

Job* CloudFlowManager::findJob(const std::string& jobID) const {
    return registry_.search(jobID);
}

Job* CloudFlowManager::findJobInHistory(const std::string& jobID) const {
    return history_.search(jobID);
}

std::vector<Job*> CloudFlowManager::allJobs() const {
    return registry_.list();
}

std::vector<Job*> CloudFlowManager::incomingJobs() const {
    return queue_.toVector();
}

std::vector<Job*> CloudFlowManager::scheduledJobs() const {
    return heap_.toVector();
}

std::vector<Job*> CloudFlowManager::extractionOrder() const {
    return heap_.extractionOrder();
}

std::vector<Job*> CloudFlowManager::historyJobs() const {
    return history_.toVector();
}

Worker* CloudFlowManager::workerForJob(const std::string& jobID) {
    for (auto& worker : workers_) {
        if (worker.currentJob() != nullptr && worker.currentJob()->jobID == jobID) return &worker;
    }
    return nullptr;
}

const Worker* CloudFlowManager::workerForJob(const std::string& jobID) const {
    for (const auto& worker : workers_) {
        if (worker.currentJob() != nullptr && worker.currentJob()->jobID == jobID) return &worker;
    }
    return nullptr;
}

int CloudFlowManager::availableWorkerCount() const {
    int available = 0;
    for (const auto& worker : workers_) {
        if (worker.isAvailable()) ++available;
    }
    return available;
}

int CloudFlowManager::countByStatus(JobStatus status) const {
    int total = 0;
    for (const auto* job : registry_.list()) {
        if (job->status == status) ++total;
    }
    return total;
}

}  // namespace cloudflow
