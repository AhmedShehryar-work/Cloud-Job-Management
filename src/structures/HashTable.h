// CloudFlow - Job registry (hand written Hash Table with separate chaining)
//
// This structure OWNS the Job objects: every Job lives inside exactly one
// chain node. All other structures hold non-owning Job* pointers, therefore the
// nodes are individually heap allocated (never moved) and a Job* handed out by
// search()/list() stays valid for the whole lifetime of the registry.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "models/Job.h"

namespace cloudflow {

// std::unordered_map / std::map are intentionally NOT used.
class HashTable {
public:
    static constexpr int kDefaultBucketCount = 17;

    explicit HashTable(int bucketCount = kDefaultBucketCount);
    ~HashTable();

    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    // Inserts a copy of the job. Returns the stored job, or nullptr when the
    // jobID already exists.
    Job* insert(const Job& job);
    Job* search(const std::string& jobID) const;
    bool remove(const std::string& jobID);
    void clear();
    std::size_t hashFunction(const std::string& key) const;

    // Registry iteration ordered by submission sequence (stable for the GUI).
    std::vector<Job*> list() const;
    // Bucket contents as plain strings, e.g. buckets()[3] == {"J104", "J101"}.
    std::vector<std::vector<std::string>> buckets() const;
    std::string display() const;

    int count() const { return count_; }
    int bucketCount() const { return bucketCount_; }
    // Number of nodes that had to share an already occupied bucket.
    int collisions() const;

    bool contains(const std::string& jobID) const { return search(jobID) != nullptr; }

private:
    struct Node {
        Job job;
        Node* next = nullptr;
        explicit Node(const Job& j) : job(j) {}
    };

    Node** chains_ = nullptr;
    int bucketCount_ = 0;
    int count_ = 0;
};

}  // namespace cloudflow
