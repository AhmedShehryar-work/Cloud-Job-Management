// CloudFlow - Simulated execution worker

#pragma once

#include <string>

#include "models/Job.h"

namespace cloudflow {

class Worker {
public:
    explicit Worker(std::string id);

    const std::string& id() const { return id_; }
    bool isBusy() const { return job_ != nullptr; }
    bool isAvailable() const { return job_ == nullptr; }
    Job* currentJob() const { return job_; }

    // Only callable when the worker is available.
    void assign(Job* job);
    // Advances the running job by one tick. Returns true when the job reached
    // zero remaining time on this tick (the caller finalises it).
    bool advanceTick();
    // Detaches the job without changing it (used for failures).
    Job* release();

private:
    std::string id_;
    Job* job_ = nullptr;
};

}  // namespace cloudflow
