// CloudFlow - core unit tests (no HTTP, no frontend)
//
// A deliberately tiny assertion harness keeps the test target dependency free.
// Build with CMake and run `cloudflow_tests` (or `ctest`).

#include <iostream>
#include <string>
#include <vector>

#include "core/CloudFlowManager.h"
#include "models/Job.h"
#include "structures/HashTable.h"
#include "structures/JobHistory.h"
#include "structures/JobQueue.h"
#include "structures/MaxHeap.h"

using namespace cloudflow;

namespace cloudflow {
// Lets CHECK_EQ print readable enum values on failure (ADL finds this overload).
inline std::ostream& operator<<(std::ostream& out, JobStatus status) {
    out << toString(status);
    return out;
}
}  // namespace cloudflow

namespace {

int g_checks = 0;
int g_failures = 0;
std::string g_currentTest;

void reportFailure(const std::string& what, const char* file, int line) {
    ++g_failures;
    std::cout << "  FAIL [" << g_currentTest << "] " << what << " (" << file << ":" << line << ")\n";
}

void checkTrue(bool condition, const std::string& what, const char* file, int line) {
    ++g_checks;
    if (!condition) reportFailure(what, file, line);
}

template <typename A, typename B>
void checkEqual(const A& actual, const B& expected, const std::string& what, const char* file,
                int line) {
    ++g_checks;
    if (!(actual == expected)) {
        ++g_failures;
        std::cout << "  FAIL [" << g_currentTest << "] " << what << " (expected '" << expected
                  << "', got '" << actual << "') (" << file << ":" << line << ")\n";
    }
}

#define CHECK(cond) checkTrue((cond), #cond, __FILE__, __LINE__)
#define CHECK_EQ(actual, expected) checkEqual((actual), (expected), #actual, __FILE__, __LINE__)

Job makeJob(const std::string& id, int priority, std::uint64_t sequence, int executionTime = 3) {
    Job job(id, "user-" + id, "desc " + id, priority, executionTime, sequence);
    job.status = JobStatus::WAITING;
    return job;
}

// ---------------------------------------------------------------------------
// A. Queue
// ---------------------------------------------------------------------------
void testQueueFifoOrder() {
    g_currentTest = "queue FIFO order";
    Job a = makeJob("A", 1, 1);
    Job b = makeJob("B", 2, 2);
    Job c = makeJob("C", 3, 3);

    JobQueue queue(8);
    CHECK(queue.isEmpty());
    CHECK(queue.enqueue(&a));
    CHECK(queue.enqueue(&b));
    CHECK(queue.enqueue(&c));
    CHECK_EQ(queue.size(), 3);
    CHECK_EQ(queue.peek()->jobID, std::string("A"));

    Job* first = queue.dequeue();
    Job* second = queue.dequeue();
    Job* third = queue.dequeue();
    CHECK(first == &a);
    CHECK(second == &b);
    CHECK(third == &c);
    CHECK(queue.isEmpty());
    CHECK(queue.dequeue() == nullptr);
    CHECK(queue.peek() == nullptr);
}

void testQueueCircularWrapAround() {
    g_currentTest = "queue circular wrap-around";
    Job jobs[5] = {makeJob("A", 1, 1), makeJob("B", 1, 2), makeJob("C", 1, 3), makeJob("D", 1, 4),
                   makeJob("E", 1, 5)};

    JobQueue queue(3);
    CHECK(queue.enqueue(&jobs[0]));
    CHECK(queue.enqueue(&jobs[1]));
    CHECK(queue.enqueue(&jobs[2]));
    CHECK(queue.isFull());
    CHECK(!queue.enqueue(&jobs[3]));

    CHECK(queue.dequeue() == &jobs[0]);
    CHECK(queue.dequeue() == &jobs[1]);
    CHECK(queue.enqueue(&jobs[3]));
    CHECK(queue.enqueue(&jobs[4]));
    CHECK(queue.isFull());

    const auto snapshot = queue.toVector();
    CHECK_EQ(static_cast<int>(snapshot.size()), 3);
    CHECK_EQ(snapshot[0]->jobID, std::string("C"));
    CHECK_EQ(snapshot[1]->jobID, std::string("D"));
    CHECK_EQ(snapshot[2]->jobID, std::string("E"));

    queue.clear();
    CHECK(queue.isEmpty());
    CHECK_EQ(queue.size(), 0);
}

// ---------------------------------------------------------------------------
// B. Max Heap
// ---------------------------------------------------------------------------
void testHeapPriorityOrdering() {
    g_currentTest = "heap priority ordering";
    Job low = makeJob("LOW", 2, 1);
    Job high = makeJob("HIGH", 9, 2);
    Job mid = makeJob("MID", 5, 3);
    Job top = makeJob("TOP", 10, 4);

    MaxHeap heap;
    CHECK(heap.isEmpty());
    heap.insert(&low);
    heap.insert(&high);
    heap.insert(&mid);
    heap.insert(&top);
    CHECK_EQ(heap.size(), 4);
    CHECK(heap.peek() == &top);

    std::vector<std::string> order;
    while (!heap.isEmpty()) order.push_back(heap.extractMax()->jobID);
    CHECK_EQ(static_cast<int>(order.size()), 4);
    CHECK_EQ(order[0], std::string("TOP"));
    CHECK_EQ(order[1], std::string("HIGH"));
    CHECK_EQ(order[2], std::string("MID"));
    CHECK_EQ(order[3], std::string("LOW"));
    CHECK(heap.extractMax() == nullptr);
    CHECK(heap.peek() == nullptr);
}

void testHeapEqualPrioritySubmissionOrder() {
    g_currentTest = "heap equal-priority submission order";
    Job first = makeJob("FIRST", 7, 10);
    Job second = makeJob("SECOND", 7, 11);
    Job third = makeJob("THIRD", 7, 12);
    Job urgent = makeJob("URGENT", 8, 13);

    MaxHeap heap;
    heap.insert(&third);   // inserted out of submission order on purpose
    heap.insert(&first);
    heap.insert(&urgent);
    heap.insert(&second);

    CHECK(heap.extractMax() == &urgent);
    CHECK(heap.extractMax() == &first);
    CHECK(heap.extractMax() == &second);
    CHECK(heap.extractMax() == &third);
}

void testHeapUpdatePriority() {
    g_currentTest = "heap updatePriority";
    Job a = makeJob("A", 3, 1);
    Job b = makeJob("B", 6, 2);
    Job c = makeJob("C", 8, 3);

    MaxHeap heap;
    heap.insert(&a);
    heap.insert(&b);
    heap.insert(&c);
    CHECK(heap.peek() == &c);

    // Raise A above everything.
    CHECK(heap.updatePriority("A", 10));
    CHECK_EQ(a.priority, 10);
    CHECK(heap.peek() == &a);
    CHECK_EQ(heap.indexOf("A"), 0);

    // Lower it again, C must become the maximum.
    CHECK(heap.updatePriority("A", 1));
    CHECK_EQ(a.priority, 1);
    CHECK(heap.peek() == &c);
    CHECK(heap.indexOf("B") >= 0);

    CHECK(!heap.updatePriority("MISSING", 5));
    CHECK_EQ(static_cast<int>(heap.toVector().size()), 3);

    // Extraction order must honour the new priorities (C=8, B=6, A=1).
    const auto order = heap.extractionOrder();
    CHECK_EQ(static_cast<int>(order.size()), 3);
    CHECK_EQ(order[0]->jobID, std::string("C"));
    CHECK_EQ(order[1]->jobID, std::string("B"));
    CHECK_EQ(order[2]->jobID, std::string("A"));
    CHECK_EQ(heap.size(), 3);  // extractionOrder() must not mutate the heap
}

void testHeapEmptyBehaviour() {
    g_currentTest = "heap empty handling";
    MaxHeap heap;
    CHECK(heap.isEmpty());
    CHECK(heap.extractMax() == nullptr);
    CHECK(heap.peek() == nullptr);
    CHECK(heap.toVector().empty());
    CHECK(heap.extractionOrder().empty());
    CHECK_EQ(heap.display(), std::string("MaxHeap(size=0): <empty>"));
    CHECK(!heap.updatePriority("NOPE", 4));
}

// ---------------------------------------------------------------------------
// C. Hash Table
// ---------------------------------------------------------------------------
void testHashTableInsertSearchRemove() {
    g_currentTest = "hash table insert/search/remove";
    HashTable table(7);
    CHECK_EQ(table.count(), 0);

    const Job job = makeJob("J200", 4, 1);
    Job* stored = table.insert(job);
    CHECK(stored != nullptr);
    CHECK_EQ(stored->jobID, std::string("J200"));
    CHECK_EQ(table.count(), 1);

    Job* found = table.search("J200");
    CHECK(found == stored);
    CHECK(found != nullptr && found->priority == 4);

    // Duplicate IDs are rejected and do not change the registry.
    CHECK(table.insert(job) == nullptr);
    CHECK_EQ(table.count(), 1);

    CHECK(table.search("UNKNOWN") == nullptr);
    CHECK(table.remove("J200"));
    CHECK(table.search("J200") == nullptr);
    CHECK_EQ(table.count(), 0);
    CHECK(!table.remove("J200"));
}

void testHashTableCollisionHandling() {
    g_currentTest = "hash table collision handling";
    HashTable table(5);  // tiny table forces collisions

    std::vector<Job> jobs;
    jobs.reserve(40);
    for (int i = 0; i < 40; ++i) {
        jobs.push_back(makeJob("JOB" + std::to_string(100 + i), (i % 10) + 1,
                               static_cast<std::uint64_t>(i + 1)));
    }

    for (const auto& job : jobs) {
        Job* stored = table.insert(job);
        CHECK(stored != nullptr);
    }
    CHECK_EQ(table.count(), 40);
    CHECK(table.collisions() > 0);

    for (const auto& job : jobs) {
        Job* found = table.search(job.jobID);
        CHECK(found != nullptr);
        if (found != nullptr) CHECK_EQ(found->priority, job.priority);
    }

    // Bucket 0 must hold several chained jobs.
    int maxChain = 0;
    for (const auto& chain : table.buckets()) {
        if (static_cast<int>(chain.size()) > maxChain) maxChain = static_cast<int>(chain.size());
    }
    CHECK(maxChain >= 2);

    // Removing from the middle of a chain keeps the rest reachable.
    CHECK(table.remove("JOB105"));
    CHECK(table.search("JOB105") == nullptr);
    CHECK_EQ(table.count(), 39);
    int stillFound = 0;
    for (const auto& job : jobs) {
        if (table.search(job.jobID) != nullptr) ++stillFound;
    }
    CHECK_EQ(stillFound, 39);
}

void testHashTableHashFunction() {
    g_currentTest = "hash table hash function";
    HashTable table(17);
    for (const char* rawKey : {"J101", "J102", "abc", "", "device-42"}) {
        const std::string key(rawKey);
        const std::size_t bucket = table.hashFunction(key);
        CHECK(bucket < static_cast<std::size_t>(table.bucketCount()));
        CHECK_EQ(table.hashFunction(key), bucket);  // deterministic
    }
    CHECK(table.hashFunction("J101") < static_cast<std::size_t>(table.bucketCount()));
}

// ---------------------------------------------------------------------------
// D. Singly linked list (history)
// ---------------------------------------------------------------------------
void testHistoryLinkedList() {
    g_currentTest = "history linked list";
    JobHistory history;
    CHECK(history.isEmpty());
    CHECK(history.search("A") == nullptr);
    CHECK_EQ(history.size(), 0);

    Job a = makeJob("A", 3, 1);
    Job b = makeJob("B", 5, 2);
    Job c = makeJob("C", 9, 3);
    a.status = JobStatus::COMPLETED;
    b.status = JobStatus::FAILED;
    c.status = JobStatus::COMPLETED;

    history.append(&a);
    history.append(&b);
    history.append(&c);
    CHECK_EQ(history.size(), 3);
    CHECK(!history.isEmpty());
    CHECK(history.search("B") == &b);

    const auto ordered = history.toVector();
    CHECK_EQ(static_cast<int>(ordered.size()), 3);
    CHECK(ordered[0] == &a);  // O(1) tail append keeps insertion order
    CHECK(ordered[1] == &b);
    CHECK(ordered[2] == &c);
    CHECK(history.display().find("COMPLETED") != std::string::npos);
}

// ---------------------------------------------------------------------------
// E. Manager: submission, pipeline, execution
// ---------------------------------------------------------------------------
void testManagerSubmissionAndDuplicates() {
    g_currentTest = "manager submission + duplicate rejection";
    CloudFlowManager manager;

    Job* created = nullptr;
    CHECK(manager.submitJob("J101", "u1", "Image Processing", 3, 3, &created).ok);
    CHECK(created != nullptr);
    CHECK_EQ(created->status, JobStatus::WAITING);
    CHECK_EQ(manager.totalJobs(), 1);
    CHECK_EQ(manager.queue().size(), 1);
    CHECK_EQ(manager.countByStatus(JobStatus::WAITING), 1);

    const Result duplicate = manager.submitJob("J101", "u2", "Again", 5, 2, nullptr);
    CHECK(!duplicate.ok);
    CHECK_EQ(duplicate.code, std::string("DUPLICATE_JOB_ID"));
    CHECK_EQ(manager.totalJobs(), 1);

    const Result badPriority = manager.submitJob("J102", "u1", "Bad priority", 0, 2, nullptr);
    CHECK(!badPriority.ok);
    CHECK_EQ(badPriority.code, std::string("INVALID_PRIORITY"));

    const Result badExecution = manager.submitJob("J103", "u1", "Bad ticks", 5, 0, nullptr);
    CHECK(!badExecution.ok);
    CHECK_EQ(badExecution.code, std::string("INVALID_EXECUTION_TIME"));

    const Result badID = manager.submitJob("bad id", "u1", "Spaces", 5, 2, nullptr);
    CHECK(!badID.ok);
    CHECK_EQ(badID.code, std::string("INVALID_JOB_ID"));

    const Result emptyDesc = manager.submitJob("J104", "u1", "   ", 5, 2, nullptr);
    CHECK(!emptyDesc.ok);
    CHECK_EQ(emptyDesc.code, std::string("INVALID_DESCRIPTION"));

    // Registry and queue stay consistent after every rejection.
    CHECK_EQ(manager.totalJobs(), 1);
    CHECK_EQ(manager.queue().size(), 1);
    CHECK(manager.findJob("J102") == nullptr);
}

void testManagerQueueOverflowRollback() {
    g_currentTest = "manager queue overflow rollback";
    CloudFlowManager manager;
    const int capacity = manager.queue().capacity();
    for (int i = 0; i < capacity; ++i) {
        const std::string id = "J" + std::to_string(1000 + i);
        CHECK(manager.submitJob(id, "u1", "bulk job", 5, 2, nullptr).ok);
    }
    CHECK_EQ(manager.totalJobs(), capacity);
    CHECK(manager.queue().isFull());

    const Result overflow = manager.submitJob("OVERFLOW", "u1", "too many", 5, 2, nullptr);
    CHECK(!overflow.ok);
    CHECK_EQ(overflow.code, std::string("QUEUE_FULL"));
    CHECK(manager.findJob("OVERFLOW") == nullptr);
    CHECK_EQ(manager.totalJobs(), capacity);
}

void testManagerSchedulingAndWorkers() {
    g_currentTest = "manager scheduling + worker availability";
    CloudFlowManager manager;

    // Priority 9 and 10 jobs, plus two equal priority jobs for the tie-break.
    CHECK(manager.submitJob("J101", "u1", "Image Processing", 3, 3, nullptr).ok);
    CHECK(manager.submitJob("J102", "u2", "Database Backup", 9, 2, nullptr).ok);
    CHECK(manager.submitJob("J103", "u3", "Video Rendering", 5, 4, nullptr).ok);
    CHECK(manager.submitJob("J104", "u4", "AI Inference", 10, 1, nullptr).ok);
    CHECK(manager.submitJob("J105", "u5", "Equal A", 5, 2, nullptr).ok);

    // Nothing can be scheduled before the transfer.
    const Result tooEarly = manager.scheduleNextJob(nullptr, nullptr);
    CHECK(!tooEarly.ok);
    CHECK_EQ(tooEarly.code, std::string("HEAP_EMPTY"));

    int transferred = 0;
    CHECK(manager.transferIncomingToScheduler(&transferred).ok);
    CHECK_EQ(transferred, 5);
    CHECK(manager.queue().isEmpty());
    CHECK_EQ(manager.heap().size(), 5);
    CHECK_EQ(manager.countByStatus(JobStatus::SCHEDULED), 5);

    Job* scheduled = nullptr;
    std::string workerID;
    CHECK(manager.scheduleNextJob(&scheduled, &workerID).ok);
    CHECK(scheduled != nullptr);
    CHECK_EQ(scheduled->jobID, std::string("J104"));  // highest priority (10)
    CHECK_EQ(scheduled->status, JobStatus::RUNNING);
    CHECK_EQ(workerID, std::string("W1"));
    CHECK_EQ(manager.availableWorkerCount(), 2);
    CHECK(manager.workerForJob("J104") != nullptr);

    CHECK(manager.scheduleNextJob(&scheduled, &workerID).ok);
    CHECK_EQ(scheduled->jobID, std::string("J102"));  // next highest (9)
    CHECK_EQ(workerID, std::string("W2"));

    CHECK(manager.scheduleNextJob(&scheduled, &workerID).ok);
    CHECK_EQ(scheduled->jobID, std::string("J103"));  // priority 5, earliest submission
    CHECK_EQ(workerID, std::string("W3"));
    CHECK_EQ(manager.availableWorkerCount(), 0);

    // All workers are busy: the heap must not be mutated.
    const int heapBefore = manager.heap().size();
    const Result noWorker = manager.scheduleNextJob(&scheduled, nullptr);
    CHECK(!noWorker.ok);
    CHECK_EQ(noWorker.code, std::string("NO_AVAILABLE_WORKER"));
    CHECK_EQ(manager.heap().size(), heapBefore);

    // A job can never run on two workers.
    CHECK_EQ(manager.countByStatus(JobStatus::RUNNING), 3);
}

void testManagerEqualPrioritySubmissionOrder() {
    g_currentTest = "manager equal-priority submission order";
    CloudFlowManager manager;
    CHECK(manager.submitJob("FIRST", "u1", "first", 6, 2, nullptr).ok);
    CHECK(manager.submitJob("SECOND", "u2", "second", 6, 2, nullptr).ok);
    CHECK(manager.submitJob("THIRD", "u3", "third", 6, 2, nullptr).ok);
    manager.transferIncomingToScheduler();

    std::vector<std::string> order;
    for (const Job* job : manager.extractionOrder()) order.push_back(job->jobID);
    CHECK_EQ(static_cast<int>(order.size()), 3);
    CHECK_EQ(order[0], std::string("FIRST"));
    CHECK_EQ(order[1], std::string("SECOND"));
    CHECK_EQ(order[2], std::string("THIRD"));
}

void testManagerExecutionTick() {
    g_currentTest = "manager execution tick + completion";
    CloudFlowManager manager;
    CHECK(manager.submitJob("FAST", "u1", "one tick", 8, 1, nullptr).ok);
    CHECK(manager.submitJob("SLOW", "u2", "three ticks", 5, 3, nullptr).ok);
    manager.transferIncomingToScheduler();

    Job* running = nullptr;
    CHECK(manager.scheduleNextJob(&running, nullptr).ok);
    CHECK_EQ(running->jobID, std::string("FAST"));

    TickOutcome tick1 = manager.advanceTick();
    CHECK_EQ(tick1.tick, 1);
    CHECK_EQ(static_cast<int>(tick1.completed.size()), 1);
    CHECK_EQ(tick1.completed[0]->jobID, std::string("FAST"));
    CHECK_EQ(tick1.completed[0]->status, JobStatus::COMPLETED);
    CHECK_EQ(manager.history().size(), 1);
    CHECK(manager.history().search("FAST") != nullptr);
    CHECK_EQ(manager.availableWorkerCount(), 3);  // the worker was released

    // Completed jobs must not be completed twice.
    TickOutcome tick2 = manager.advanceTick();
    CHECK_EQ(static_cast<int>(tick2.completed.size()), 0);
    CHECK_EQ(manager.history().size(), 1);
    CHECK_EQ(manager.countByStatus(JobStatus::COMPLETED), 1);

    // Next job progresses but needs three ticks.
    CHECK(manager.scheduleNextJob(&running, nullptr).ok);
    CHECK_EQ(running->jobID, std::string("SLOW"));
    CHECK_EQ(running->remainingTime, 3);
    const TickOutcome t3 = manager.advanceTick();
    CHECK_EQ(static_cast<int>(t3.completed.size()), 0);
    CHECK_EQ(running->remainingTime, 2);
    CHECK_EQ(running->progressPercent(), 33);
    manager.advanceTick();
    CHECK_EQ(running->remainingTime, 1);
    const TickOutcome t5 = manager.advanceTick();
    CHECK_EQ(static_cast<int>(t5.completed.size()), 1);
    CHECK_EQ(manager.history().size(), 2);
    CHECK_EQ(running->remainingTime, 0);
}

void testManagerJobFailure() {
    g_currentTest = "manager job failure";
    CloudFlowManager manager;
    CHECK(manager.submitJob("F1", "u1", "will fail", 7, 5, nullptr).ok);
    CHECK(manager.submitJob("F2", "u2", "will wait", 6, 5, nullptr).ok);

    // Cannot fail a job that is not running yet.
    Job* failed = nullptr;
    const Result tooEarly = manager.failJob("F2", &failed);
    CHECK(!tooEarly.ok);
    CHECK_EQ(tooEarly.code, std::string("INVALID_STATE"));

    manager.transferIncomingToScheduler();
    Job* running = nullptr;
    CHECK(manager.scheduleNextJob(&running, nullptr).ok);
    CHECK_EQ(running->jobID, std::string("F1"));

    CHECK(manager.failJob("F1", &failed).ok);
    CHECK(failed != nullptr);
    CHECK_EQ(failed->status, JobStatus::FAILED);
    CHECK_EQ(manager.history().size(), 1);
    CHECK(manager.history().search("F1") == failed);
    CHECK_EQ(manager.availableWorkerCount(), 3);
    CHECK_EQ(manager.countByStatus(JobStatus::FAILED), 1);

    // Failure cannot be applied twice and unknown jobs are reported.
    const Result twice = manager.failJob("F1", nullptr);
    CHECK(!twice.ok);
    CHECK_EQ(twice.code, std::string("INVALID_STATE"));
    const Result missing = manager.failJob("NOPE", nullptr);
    CHECK(!missing.ok);
    CHECK_EQ(missing.code, std::string("JOB_NOT_FOUND"));
    CHECK_EQ(manager.history().size(), 1);
}

void testManagerPriorityUpdate() {
    g_currentTest = "manager priority update";
    CloudFlowManager manager;
    CHECK(manager.submitJob("P1", "u1", "low", 2, 3, nullptr).ok);
    CHECK(manager.submitJob("P2", "u2", "high", 9, 3, nullptr).ok);
    manager.transferIncomingToScheduler();
    CHECK_EQ(manager.heap().peek()->jobID, std::string("P2"));

    // Raising the queued job must restore the heap ordering.
    CHECK(manager.updatePriority("P1", 10).ok);
    CHECK_EQ(manager.findJob("P1")->priority, 10);
    CHECK_EQ(manager.heap().peek()->jobID, std::string("P1"));
    CHECK_EQ(manager.heap().indexOf("P1"), 0);

    // Lowering it again puts P2 back on top.
    CHECK(manager.updatePriority("P1", 1).ok);
    CHECK_EQ(manager.heap().peek()->jobID, std::string("P2"));

    // Invalid values and unknown jobs are rejected.
    CHECK(!manager.updatePriority("P1", 11).ok);
    CHECK(!manager.updatePriority("P1", 0).ok);
    CHECK(!manager.updatePriority("NOPE", 5).ok);

    // A running job can be re-prioritised, a finished one cannot.
    Job* running = nullptr;
    CHECK(manager.scheduleNextJob(&running, nullptr).ok);
    CHECK_EQ(running->jobID, std::string("P2"));
    CHECK(manager.updatePriority("P2", 4).ok);
    CHECK_EQ(running->priority, 4);
    manager.advanceTick();
    manager.advanceTick();
    manager.advanceTick();
    CHECK_EQ(manager.countByStatus(JobStatus::COMPLETED), 1);
    const Result finished = manager.updatePriority("P2", 7);
    CHECK(!finished.ok);
    CHECK_EQ(finished.code, std::string("INVALID_STATE"));
}

void testManagerFullPipeline() {
    g_currentTest = "manager full pipeline";
    CloudFlowManager manager;
    CHECK(manager.submitJob("J101", "u1", "Image Processing", 3, 3, nullptr).ok);
    CHECK(manager.submitJob("J102", "u2", "Database Backup", 9, 2, nullptr).ok);
    CHECK(manager.submitJob("J103", "u3", "Video Rendering", 5, 4, nullptr).ok);
    CHECK(manager.submitJob("J104", "u4", "AI Inference", 10, 1, nullptr).ok);
    CHECK_EQ(manager.totalJobs(), 4);
    CHECK_EQ(manager.countByStatus(JobStatus::WAITING), 4);

    manager.transferIncomingToScheduler();
    CHECK_EQ(manager.countByStatus(JobStatus::SCHEDULED), 4);

    Job* job = nullptr;
    CHECK(manager.scheduleNextJob(&job, nullptr).ok);
    CHECK(manager.scheduleNextJob(&job, nullptr).ok);
    CHECK(manager.scheduleNextJob(&job, nullptr).ok);
    CHECK_EQ(manager.countByStatus(JobStatus::RUNNING), 3);
    CHECK_EQ(manager.heap().size(), 1);
    CHECK_EQ(manager.heap().peek()->jobID, std::string("J101"));

    // One job fails while the others finish through ticks: J104 (1 tick),
    // J103 (4 ticks); J101 is still waiting inside the heap.
    CHECK(manager.failJob("J102", nullptr).ok);
    for (int i = 0; i < 6; ++i) manager.advanceTick();
    CHECK_EQ(manager.countByStatus(JobStatus::COMPLETED), 2);
    CHECK_EQ(manager.countByStatus(JobStatus::FAILED), 1);
    CHECK_EQ(manager.history().size(), 3);
    CHECK_EQ(manager.countByStatus(JobStatus::RUNNING), 0);
    CHECK_EQ(manager.availableWorkerCount(), 3);
    CHECK_EQ(manager.heap().size(), 1);

    // The last job finally runs and completes too.
    CHECK(manager.scheduleNextJob(&job, nullptr).ok);
    CHECK_EQ(job->jobID, std::string("J101"));
    for (int i = 0; i < 3; ++i) manager.advanceTick();
    CHECK_EQ(manager.countByStatus(JobStatus::COMPLETED), 3);
    CHECK_EQ(manager.history().size(), 4);
    CHECK_EQ(manager.totalJobs(), 4);
    CHECK_EQ(manager.heap().size(), 0);
    CHECK_EQ(manager.availableWorkerCount(), 3);

    // Registry search still finds finished jobs (hash table owns them).
    CHECK(manager.findJob("J101") != nullptr);
    CHECK_EQ(manager.findJob("J101")->status, JobStatus::COMPLETED);
    CHECK(manager.findJob("MISSING") == nullptr);
}

void testManagerHistoryOrder() {
    g_currentTest = "manager history ordering";
    CloudFlowManager manager;
    CHECK(manager.submitJob("H1", "u1", "one tick", 10, 1, nullptr).ok);
    CHECK(manager.submitJob("H2", "u2", "two ticks", 9, 2, nullptr).ok);
    manager.transferIncomingToScheduler();
    manager.scheduleNextJob(nullptr, nullptr);
    manager.scheduleNextJob(nullptr, nullptr);

    manager.advanceTick();  // H1 completes
    manager.advanceTick();  // H2 completes

    const auto finished = manager.historyJobs();
    CHECK_EQ(static_cast<int>(finished.size()), 2);
    CHECK_EQ(finished[0]->jobID, std::string("H1"));  // completion order is preserved
    CHECK_EQ(finished[1]->jobID, std::string("H2"));
    CHECK(manager.history().display().find("H2") != std::string::npos);

    // The linked list only reports terminal jobs.
    CHECK_EQ(manager.countByStatus(JobStatus::COMPLETED), 2);
    CHECK_EQ(manager.countByStatus(JobStatus::SCHEDULED), 0);
}

void testManagerResetAndDemoScenario() {
    g_currentTest = "manager reset and demo scenario";
    CloudFlowManager manager;
    manager.loadDemoScenario();

    CHECK_EQ(manager.totalJobs(), 10);
    CHECK_EQ(manager.queue().size(), 2);
    CHECK_EQ(manager.heap().size(), 4);
    CHECK_EQ(manager.history().size(), 2);
    CHECK_EQ(manager.countByStatus(JobStatus::RUNNING), 2);
    CHECK_EQ(manager.availableWorkerCount(), 1);
    CHECK_EQ(manager.countByStatus(JobStatus::COMPLETED), 1);
    CHECK_EQ(manager.countByStatus(JobStatus::FAILED), 1);

    manager.reset();
    CHECK_EQ(manager.totalJobs(), 0);
    CHECK_EQ(manager.queue().size(), 0);
    CHECK_EQ(manager.heap().size(), 0);
    CHECK_EQ(manager.history().size(), 0);
    CHECK_EQ(manager.availableWorkerCount(), 3);
    CHECK_EQ(manager.tickCount(), 0);
    CHECK(manager.findJob("J101") == nullptr);

    // Manager remains fully usable after reset.
    CHECK(manager.submitJob("J101", "u1", "Fresh start", 5, 2, nullptr).ok);
    CHECK_EQ(manager.totalJobs(), 1);
    CHECK_EQ(manager.queue().size(), 1);
}

}  // namespace

int main() {
    std::cout << "CloudFlow core test suite\n";

    testQueueFifoOrder();
    testQueueCircularWrapAround();
    testHeapPriorityOrdering();
    testHeapEqualPrioritySubmissionOrder();
    testHeapUpdatePriority();
    testHeapEmptyBehaviour();
    testHashTableInsertSearchRemove();
    testHashTableCollisionHandling();
    testHashTableHashFunction();
    testHistoryLinkedList();
    testManagerSubmissionAndDuplicates();
    testManagerQueueOverflowRollback();
    testManagerSchedulingAndWorkers();
    testManagerEqualPrioritySubmissionOrder();
    testManagerExecutionTick();
    testManagerJobFailure();
    testManagerPriorityUpdate();
    testManagerFullPipeline();
    testManagerHistoryOrder();
    testManagerResetAndDemoScenario();

    std::cout << "\n" << (g_checks - g_failures) << "/" << g_checks << " checks passed\n";
    if (g_failures > 0) {
        std::cout << g_failures << " check(s) FAILED\n";
        return 1;
    }
    std::cout << "All tests passed.\n";
    return 0;
}
