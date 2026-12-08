// CloudFlow - Incoming job queue (hand written circular FIFO buffer)

#pragma once

#include <vector>

#include "models/Job.h"

namespace cloudflow {

// Fixed capacity circular array queue. std::queue is intentionally NOT used.
class JobQueue {
public:
    static constexpr int kDefaultCapacity = 128;

    explicit JobQueue(int capacity = kDefaultCapacity);
    ~JobQueue();

    JobQueue(const JobQueue&) = delete;
    JobQueue& operator=(const JobQueue&) = delete;

    // Returns false when the queue is full.
    bool enqueue(Job* job);
    // Returns nullptr when the queue is empty.
    Job* dequeue();
    // Returns nullptr when the queue is empty.
    Job* peek() const;

    bool isEmpty() const { return count_ == 0; }
    bool isFull() const { return count_ == capacity_; }

    int size() const { return count_; }
    int capacity() const { return capacity_; }

    // FIFO order snapshot (front first).
    std::vector<Job*> toVector() const;
    // Human readable dump, used by the test suite.
    std::string display() const;
    void clear();

private:
    int physicalIndex(int logicalIndex) const {
        return (front_ + logicalIndex) % capacity_;
    }

    Job** buffer_ = nullptr;
    int capacity_ = 0;
    int front_ = 0;
    int count_ = 0;
};

}  // namespace cloudflow
