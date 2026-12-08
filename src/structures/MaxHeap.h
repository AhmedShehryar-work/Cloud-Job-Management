// CloudFlow - Priority scheduler (hand written array based Max Heap)

#pragma once

#include <string>
#include <vector>

#include "models/Job.h"

namespace cloudflow {

// Array based Max Heap. std::priority_queue is intentionally NOT used.
// Ordering: highest priority first, ties broken by earliest submission.
class MaxHeap {
public:
    MaxHeap() = default;
    ~MaxHeap();

    MaxHeap(const MaxHeap&) = delete;
    MaxHeap& operator=(const MaxHeap&) = delete;

    // Ignores duplicates of the same jobID and null pointers.
    void insert(Job* job);
    // Returns nullptr when the heap is empty.
    Job* extractMax();
    // Returns nullptr when the heap is empty.
    Job* peek() const;

    bool isEmpty() const { return size_ == 0; }
    int size() const { return size_; }
    void clear();

    // Linear scan for the job, then restores the heap property.
    // Returns false when the job is not in the heap.
    bool updatePriority(const std::string& jobID, int newPriority);
    int indexOf(const std::string& jobID) const;

    // Heap order snapshot, index 0 == root.
    std::vector<Job*> toVector() const;
    // Order in which jobs would leave the heap (peek order), computed on a copy.
    std::vector<Job*> extractionOrder() const;
    std::string display() const;

private:
    void heapifyUp(int index);
    void heapifyDown(int index);
    void swapAt(int a, int b);
    void ensureCapacity(int needed);
    static bool higher(const Job* a, const Job* b);

    Job** items_ = nullptr;
    int capacity_ = 0;
    int size_ = 0;
};

}  // namespace cloudflow
