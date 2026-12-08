#include "structures/JobHistory.h"

#include <sstream>

namespace cloudflow {

JobHistory::~JobHistory() {
    clear();
}

void JobHistory::clear() {
    // History nodes are owned, the jobs themselves are owned by the HashTable.
    Node* node = head_;
    while (node != nullptr) {
        Node* next = node->next;
        delete node;
        node = next;
    }
    head_ = nullptr;
    tail_ = nullptr;
    size_ = 0;
}

void JobHistory::append(Job* job) {
    if (job == nullptr) return;
    Node* node = new Node(job);
    if (tail_ == nullptr) {
        head_ = node;
        tail_ = node;
    } else {
        tail_->next = node;  // O(1) append thanks to the tail pointer
        tail_ = node;
    }
    ++size_;
}

Job* JobHistory::search(const std::string& jobID) const {
    for (Node* node = head_; node != nullptr; node = node->next) {
        if (node->job != nullptr && node->job->jobID == jobID) return node->job;
    }
    return nullptr;
}

std::vector<Job*> JobHistory::toVector() const {
    std::vector<Job*> jobs;
    jobs.reserve(static_cast<std::size_t>(size_));
    for (Node* node = head_; node != nullptr; node = node->next) {
        if (node->job != nullptr) jobs.push_back(node->job);
    }
    return jobs;
}

std::string JobHistory::display() const {
    std::ostringstream out;
    out << "JobHistory(size=" << size_ << "):";
    if (head_ == nullptr) out << " <empty>";
    for (Node* node = head_; node != nullptr; node = node->next) {
        out << " -> " << (node->job ? node->job->jobID : std::string("<null>"))
            << "(" << (node->job ? toString(node->job->status) : "?") << ")";
    }
    return out.str();
}

}  // namespace cloudflow
