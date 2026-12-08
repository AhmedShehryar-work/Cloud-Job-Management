// CloudFlow - Job history (hand written singly linked list, O(1) append)

#pragma once

#include <string>
#include <vector>

#include "models/Job.h"

namespace cloudflow {

// std::list is intentionally NOT used. A tail pointer keeps append() at O(1).
class JobHistory {
public:
    JobHistory() = default;
    ~JobHistory();

    JobHistory(const JobHistory&) = delete;
    JobHistory& operator=(const JobHistory&) = delete;

    void append(Job* job);
    Job* search(const std::string& jobID) const;
    bool isEmpty() const { return head_ == nullptr; }
    int size() const { return size_; }
    void clear();

    // Insertion order (oldest first).
    std::vector<Job*> toVector() const;
    std::string display() const;

private:
    struct Node {
        Job* job = nullptr;
        Node* next = nullptr;
        explicit Node(Job* j) : job(j) {}
    };

    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    int size_ = 0;
};

}  // namespace cloudflow
