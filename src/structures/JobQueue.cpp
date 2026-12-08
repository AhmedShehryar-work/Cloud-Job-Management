#include "structures/JobQueue.h"

#include <sstream>
#include <stdexcept>

namespace cloudflow {

JobQueue::JobQueue(int capacity) : capacity_(capacity) {
    if (capacity_ < 1) capacity_ = 1;
    buffer_ = new Job*[capacity_];
    for (int i = 0; i < capacity_; ++i) buffer_[i] = nullptr;
}

JobQueue::~JobQueue() {
    // The queue never owns jobs; it only clears its own buffer.
    delete[] buffer_;
    buffer_ = nullptr;
}

bool JobQueue::enqueue(Job* job) {
    if (job == nullptr || isFull()) return false;
    buffer_[(front_ + count_) % capacity_] = job;
    ++count_;
    return true;
}

Job* JobQueue::dequeue() {
    if (isEmpty()) return nullptr;
    Job* job = buffer_[front_];
    buffer_[front_] = nullptr;
    front_ = (front_ + 1) % capacity_;
    --count_;
    return job;
}

Job* JobQueue::peek() const {
    if (isEmpty()) return nullptr;
    return buffer_[front_];
}

std::vector<Job*> JobQueue::toVector() const {
    std::vector<Job*> jobs;
    jobs.reserve(static_cast<std::size_t>(count_));
    for (int i = 0; i < count_; ++i) jobs.push_back(buffer_[physicalIndex(i)]);
    return jobs;
}

std::string JobQueue::display() const {
    std::ostringstream out;
    out << "JobQueue(size=" << count_ << "/" << capacity_ << "):";
    for (int i = 0; i < count_; ++i) {
        const Job* job = buffer_[physicalIndex(i)];
        out << (i == 0 ? " [front] " : " -> ")
            << (job ? job->jobID : std::string("<null>"))
            << "(p" << (job ? job->priority : 0) << ")";
    }
    if (count_ == 0) out << " <empty>";
    return out.str();
}

void JobQueue::clear() {
    for (int i = 0; i < capacity_; ++i) buffer_[i] = nullptr;
    front_ = 0;
    count_ = 0;
}

}  // namespace cloudflow
