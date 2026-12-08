#include "structures/HashTable.h"

#include <algorithm>
#include <sstream>

namespace cloudflow {

HashTable::HashTable(int bucketCount) : bucketCount_(bucketCount) {
    if (bucketCount_ < 1) bucketCount_ = 1;
    chains_ = new Node*[bucketCount_];
    for (int i = 0; i < bucketCount_; ++i) chains_[i] = nullptr;
}

HashTable::~HashTable() {
    clear();
    delete[] chains_;
    chains_ = nullptr;
}

void HashTable::clear() {
    if (chains_ == nullptr) {
        count_ = 0;
        return;
    }
    for (int i = 0; i < bucketCount_; ++i) {
        Node* node = chains_[i];
        while (node != nullptr) {
            Node* next = node->next;
            delete node;  // also destroys the owned Job
            node = next;
        }
        chains_[i] = nullptr;
    }
    count_ = 0;
}

// djb2 string hash, folded into the bucket range.
std::size_t HashTable::hashFunction(const std::string& key) const {
    std::size_t hash = 5381;
    for (unsigned char ch : key) {
        hash = ((hash << 5) + hash) + static_cast<std::size_t>(ch);  // hash * 33 + ch
    }
    return hash % static_cast<std::size_t>(bucketCount_);
}

Job* HashTable::insert(const Job& job) {
    if (job.jobID.empty()) return nullptr;
    if (search(job.jobID) != nullptr) return nullptr;  // duplicate IDs are rejected

    const std::size_t bucket = hashFunction(job.jobID);
    Node* node = new Node(job);
    // Prepend: O(1) insertion even on a collision chain.
    node->next = chains_[bucket];
    chains_[bucket] = node;
    ++count_;
    return &chains_[bucket]->job;
}

Job* HashTable::search(const std::string& jobID) const {
    const std::size_t bucket = hashFunction(jobID);
    for (Node* node = chains_[bucket]; node != nullptr; node = node->next) {
        if (node->job.jobID == jobID) return &node->job;
    }
    return nullptr;
}

bool HashTable::remove(const std::string& jobID) {
    const std::size_t bucket = hashFunction(jobID);
    Node* previous = nullptr;
    Node* node = chains_[bucket];
    while (node != nullptr) {
        if (node->job.jobID == jobID) {
            if (previous == nullptr) {
                chains_[bucket] = node->next;
            } else {
                previous->next = node->next;
            }
            delete node;
            --count_;
            return true;
        }
        previous = node;
        node = node->next;
    }
    return false;
}

std::vector<Job*> HashTable::list() const {
    std::vector<Job*> jobs;
    jobs.reserve(static_cast<std::size_t>(count_));
    for (int i = 0; i < bucketCount_; ++i) {
        for (Node* node = chains_[i]; node != nullptr; node = node->next) {
            jobs.push_back(&node->job);
        }
    }
    std::sort(jobs.begin(), jobs.end(), [](const Job* a, const Job* b) {
        return a->submissionSequence < b->submissionSequence;
    });
    return jobs;
}

std::vector<std::vector<std::string>> HashTable::buckets() const {
    std::vector<std::vector<std::string>> out;
    out.reserve(static_cast<std::size_t>(bucketCount_));
    for (int i = 0; i < bucketCount_; ++i) {
        std::vector<std::string> chain;
        for (Node* node = chains_[i]; node != nullptr; node = node->next) {
            chain.push_back(node->job.jobID);
        }
        out.push_back(chain);
    }
    return out;
}

std::string HashTable::display() const {
    std::ostringstream out;
    out << "HashTable(buckets=" << bucketCount_ << ", jobs=" << count_ << ")";
    for (int i = 0; i < bucketCount_; ++i) {
        if (chains_[i] == nullptr) continue;
        out << "\n  [" << i << "]";
        for (Node* node = chains_[i]; node != nullptr; node = node->next) {
            out << " -> " << node->job.jobID << "(p" << node->job.priority
                << "," << toString(node->job.status) << ")";
        }
    }
    return out.str();
}

int HashTable::collisions() const {
    int extra = 0;
    for (int i = 0; i < bucketCount_; ++i) {
        int chainLength = 0;
        for (Node* node = chains_[i]; node != nullptr; node = node->next) ++chainLength;
        if (chainLength > 1) extra += chainLength - 1;
    }
    return extra;
}

}  // namespace cloudflow
