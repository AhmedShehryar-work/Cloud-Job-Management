#include "core/Worker.h"

namespace cloudflow {

Worker::Worker(std::string id) : id_(std::move(id)) {}

void Worker::assign(Job* job) {
    job_ = job;
}

bool Worker::advanceTick() {
    if (job_ == nullptr) return false;
    if (job_->remainingTime > 0) --job_->remainingTime;
    return job_->remainingTime <= 0;
}

Job* Worker::release() {
    Job* job = job_;
    job_ = nullptr;
    return job;
}

}  // namespace cloudflow
