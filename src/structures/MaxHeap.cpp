#include "structures/MaxHeap.h"

#include <sstream>

namespace cloudflow {

namespace {
constexpr int kInitialCapacity = 16;
}

MaxHeap::~MaxHeap() {
    // The heap never owns jobs.
    delete[] items_;
    items_ = nullptr;
}

void MaxHeap::clear() {
    for (int i = 0; i < size_; ++i) {
        items_[i] = nullptr;
    }
    size_ = 0;
}

bool MaxHeap::higher(const Job* a, const Job* b) {
    if (a == nullptr) return false;
    if (b == nullptr) return true;
    return higherPriority(*a, *b);
}

void MaxHeap::ensureCapacity(int needed) {
    if (needed <= capacity_) return;
    int newCapacity = capacity_ == 0 ? kInitialCapacity : capacity_ * 2;
    while (newCapacity < needed) newCapacity *= 2;
    Job** grown = new Job*[newCapacity];
    for (int i = 0; i < size_; ++i) grown[i] = items_[i];
    delete[] items_;
    items_ = grown;
    capacity_ = newCapacity;
}

void MaxHeap::swapAt(int a, int b) {
    Job* tmp = items_[a];
    items_[a] = items_[b];
    items_[b] = tmp;
}

void MaxHeap::insert(Job* job) {
    if (job == nullptr) return;
    if (indexOf(job->jobID) >= 0) return;  // no duplicates in the scheduler
    ensureCapacity(size_ + 1);
    items_[size_] = job;
    heapifyUp(size_);
    ++size_;
}

void MaxHeap::heapifyUp(int index) {
    while (index > 0) {
        const int parent = (index - 1) / 2;
        if (!higher(items_[index], items_[parent])) break;
        swapAt(index, parent);
        index = parent;
    }
}

void MaxHeap::heapifyDown(int index) {
    while (true) {
        const int left = 2 * index + 1;
        const int right = 2 * index + 2;
        int best = index;
        if (left < size_ && higher(items_[left], items_[best])) best = left;
        if (right < size_ && higher(items_[right], items_[best])) best = right;
        if (best == index) break;
        swapAt(index, best);
        index = best;
    }
}

Job* MaxHeap::extractMax() {
    if (size_ == 0) return nullptr;
    Job* top = items_[0];
    items_[0] = items_[size_ - 1];
    items_[size_ - 1] = nullptr;
    --size_;
    if (size_ > 0) heapifyDown(0);
    return top;
}

Job* MaxHeap::peek() const {
    if (size_ == 0) return nullptr;
    return items_[0];
}

int MaxHeap::indexOf(const std::string& jobID) const {
    for (int i = 0; i < size_; ++i) {
        if (items_[i] != nullptr && items_[i]->jobID == jobID) return i;
    }
    return -1;
}

bool MaxHeap::updatePriority(const std::string& jobID, int newPriority) {
    const int index = indexOf(jobID);
    if (index < 0) return false;

    const int oldPriority = items_[index]->priority;
    items_[index]->priority = newPriority;
    if (newPriority > oldPriority) {
        heapifyUp(index);
    } else if (newPriority < oldPriority) {
        heapifyDown(index);
    }
    return true;
}

std::vector<Job*> MaxHeap::toVector() const {
    std::vector<Job*> jobs;
    jobs.reserve(static_cast<std::size_t>(size_));
    for (int i = 0; i < size_; ++i) jobs.push_back(items_[i]);
    return jobs;
}

std::vector<Job*> MaxHeap::extractionOrder() const {
    // Simulates repeated extractMax() on a throwaway copy of the heap array,
    // so the original heap is never mutated.
    std::vector<Job*> copy;
    copy.reserve(static_cast<std::size_t>(size_));
    for (int i = 0; i < size_; ++i) copy.push_back(items_[i]);

    const auto higherPtr = [](const Job* a, const Job* b) { return higherPriority(*a, *b); };

    std::vector<Job*> order;
    order.reserve(copy.size());
    const int total = static_cast<int>(copy.size());
    for (int n = total; n > 0; --n) {
        order.push_back(copy[0]);
        copy[0] = copy[static_cast<std::size_t>(n) - 1];
        copy.pop_back();
        // heapifyDown on the shrinking copy
        int index = 0;
        const int size = static_cast<int>(copy.size());
        while (index < size) {
            const int left = 2 * index + 1;
            const int right = 2 * index + 2;
            int best = index;
            if (left < size && higherPtr(copy[static_cast<std::size_t>(left)], copy[static_cast<std::size_t>(best)])) best = left;
            if (right < size && higherPtr(copy[static_cast<std::size_t>(right)], copy[static_cast<std::size_t>(best)])) best = right;
            if (best == index) break;
            Job* tmp = copy[static_cast<std::size_t>(index)];
            copy[static_cast<std::size_t>(index)] = copy[static_cast<std::size_t>(best)];
            copy[static_cast<std::size_t>(best)] = tmp;
            index = best;
        }
    }
    return order;
}

std::string MaxHeap::display() const {
    std::ostringstream out;
    out << "MaxHeap(size=" << size_ << "):";
    if (size_ == 0) out << " <empty>";
    for (int i = 0; i < size_; ++i) {
        const Job* job = items_[i];
        out << " [" << i << "] " << (job ? job->jobID : std::string("<null>"))
            << "(p" << (job ? job->priority : 0)
            << ",s" << (job ? static_cast<long long>(job->submissionSequence) : 0LL) << ")";
    }
    return out.str();
}

}  // namespace cloudflow
