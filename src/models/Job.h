// CloudFlow - Job model
// A Job is a plain data object. It is owned by the JobRegistry (HashTable).
// Every other data structure (JobQueue, MaxHeap, JobHistory, Worker) only
// stores non-owning Job* pointers, so the HashTable is the single owner.

#pragma once

#include <cstdint>
#include <string>

namespace cloudflow {

enum class JobStatus {
    SUBMITTED,  // registered in the hash table, not yet queued (transient)
    WAITING,    // sitting in the incoming FIFO queue
    SCHEDULED,  // sitting in the priority Max Heap
    RUNNING,    // assigned to a worker, consuming execution ticks
    COMPLETED,  // finished, moved to history
    FAILED      // aborted, moved to history
};

inline const char* toString(JobStatus status) {
    switch (status) {
        case JobStatus::SUBMITTED: return "SUBMITTED";
        case JobStatus::WAITING:   return "WAITING";
        case JobStatus::SCHEDULED: return "SCHEDULED";
        case JobStatus::RUNNING:   return "RUNNING";
        case JobStatus::COMPLETED: return "COMPLETED";
        case JobStatus::FAILED:    return "FAILED";
    }
    return "UNKNOWN";
}

// Finished jobs (COMPLETED / FAILED) are immutable and live in history.
inline bool isTerminal(JobStatus status) {
    return status == JobStatus::COMPLETED || status == JobStatus::FAILED;
}

struct Job {
    std::string jobID;
    std::string userID;
    std::string description;
    int priority = 1;             // 1 (lowest) .. 10 (highest)
    int executionTime = 0;        // total ticks needed to finish
    int remainingTime = 0;        // ticks still required
    std::uint64_t submissionSequence = 0;  // monotonically increasing arrival order
    JobStatus status = JobStatus::SUBMITTED;

    Job() = default;

    Job(std::string id,
        std::string user,
        std::string desc,
        int jobPriority,
        int ticks,
        std::uint64_t sequence)
        : jobID(std::move(id)),
          userID(std::move(user)),
          description(std::move(desc)),
          priority(jobPriority),
          executionTime(ticks),
          remainingTime(ticks),
          submissionSequence(sequence),
          status(JobStatus::SUBMITTED) {}

    // Progress in percent, derived from the execution counters.
    int progressPercent() const {
        if (executionTime <= 0) return 100;
        const int done = executionTime - remainingTime;
        if (done <= 0) return 0;
        int pct = (done * 100) / executionTime;
        if (pct > 100) pct = 100;
        return pct;
    }

    bool isTerminal() const { return cloudflow::isTerminal(status); }
};

// Max-heap ordering rule:
//   1. higher priority wins
//   2. on equal priority, the earlier submission wins (smaller sequence)
inline bool higherPriority(const Job& a, const Job& b) {
    if (a.priority != b.priority) return a.priority > b.priority;
    return a.submissionSequence < b.submissionSequence;
}

}  // namespace cloudflow
