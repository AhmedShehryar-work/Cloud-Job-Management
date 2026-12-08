# CloudFlow — Assignment #2 Presentation & Viva Preparation Kit

This guide backs up [workflow.md](file:///home/hammad/code/dsa-ahmed/workflow.md) and the C++17 codebase with everything needed to score full marks on both the **Group Assessment Rubric (8/8)** and the **Individual Viva Rubric (12/12)**.

---

## 1. Rubric Coverage: Ready-to-Present Core Content

### 1.1 Problem Definition & Investigation
- **The Problem:** Shared cloud compute clusters receive bursts of heterogeneous jobs (ETL syncs, ML checkpoints, security audits, log compaction) from multiple teams faster than a fixed pool of compute workers can execute them. A cluster scheduler must:
  1. Register every job uniquely and allow instant status lookup by ID.
  2. Buffer incoming bursts in arrival order without dropping or shifting memory.
  3. Dispatch the highest-priority waiting job to the next free worker (breaking ties fairly by earliest submission).
  4. Track execution progress and preserve a chronological audit trail of completed and failed jobs.
- **People / Process Affected:** Cloud operations teams, ML/data engineers, and SREs submitting batch workloads to a shared compute pool.
- **Source / Inspiration:** Adapted from real batch/cloud job schedulers (e.g., **Kubernetes Job Queue**, **AWS Batch**, **Slurm**), scoped down to a deterministic single-node C++17 simulation so the behaviour of every underlying data structure is transparent and verifiable.
- **Inputs:**
  - Job submission: `jobID` (1–32 chars, `[A-Za-z0-9-_.:]`), `userID` (1–32 chars), `description` (1–120 chars), `priority` (`1..10`), `executionTime` (`1..60` ticks).
  - Operations: `submitJob`, `transferIncomingToScheduler`, `scheduleNextJob`, `updatePriority`, `advanceTick`, `failJob`, `findJob`, `reset`, `loadDemoScenario`.
- **Outputs:**
  - Structured `Result` (`ok`, `code`, `message`) or `TickOutcome` (`tick`, `completed`, `stillRunning`).
  - Live snapshots of all four structures: FIFO queue order, Max Heap array + simulated `extractMax()` preview, 17-bucket Hash Table grid + load factor/collisions, Worker slot states (`W1`–`W3`) + progress %, and chronological Job History linked list.
- **Assumptions & Boundaries:**
  - Fixed pool of **3 simulated workers** (`kWorkerCount = 3`) in [CloudFlowManager.h](file:///home/hammad/code/dsa-ahmed/src/core/CloudFlowManager.h#L49).
  - **Discrete simulation clock** (`advanceTick()` decrements `remainingTime` by 1 per tick); non-preemptive execution (running jobs are not evicted when a higher-priority job arrives).
  - **In-memory only** (no database or disk persistence); resets cleanly via `reset()`.
  - Fixed **128-slot** incoming queue (`kDefaultCapacity = 128`) and fixed **17-bucket** hash table (`kDefaultBucketCount = 17`).
  - **No STL containers** (`std::queue`, `std::priority_queue`, `std::unordered_map`, `std::list`) are used for the four core structures — all four are hand-written in C++.

---

### 1.2 DSA Selection & Justification (with Alternatives, Benefits & Limitations)

#### Architectural Foundation: Single Ownership + Non-Owning Pointers
In [Job.h](file:///home/hammad/code/dsa-ahmed/src/models/Job.h#L1-L4) and [HashTable.h](file:///home/hammad/code/dsa-ahmed/src/structures/HashTable.h#L1-L6), every `Job` lives inside **one individually heap-allocated `HashTable::Node`** that is never moved in memory. `JobQueue`, `MaxHeap`, `JobHistory`, and `Worker` only store non-owning `Job*` pointers.
- **Benefit:** Zero data duplication (updating `priority` or `remainingTime` is immediately visible everywhere), no dangling pointers during the registry's lifetime, and no double-free bugs.
- **Limitation:** Must clear non-owning structures before clearing `registry_` (see [CloudFlowManager::reset()](file:///home/hammad/code/dsa-ahmed/src/core/CloudFlowManager.cpp#L237-L247)).

| Stage | Chosen Structure | Reasonable Alternative | Why Chosen (Benefit) | Limitation |
|---|---|---|---|---|
| **1. Job Registry** | **Hash Table with Separate Chaining** ([HashTable.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/HashTable.cpp)) | Balanced BST (AVL / Red-Black Tree) or Open Addressing Hash Table | $O(1)$ average lookup/insert by `jobID`; separate chaining keeps each `Node` at a **fixed heap address** (critical for non-owning `Job*` pointers; open addressing would move objects on rehash and invalidate pointers). | No ordered range queries; fixed 17 buckets means performance degrades to $O(n)$ when $n \gg 17$ without dynamic rehashing. |
| **2. Incoming Buffer** | **Circular Array FIFO Queue** ([JobQueue.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/JobQueue.cpp)) | Naive array queue (shift on dequeue) or Linked-List Queue | True $O(1)$ `enqueue` and `dequeue` via `(front_ + count_) % capacity_` with contiguous memory and zero per-enqueue heap allocations (unlike a linked list) and zero $O(n)$ shifting (unlike a naive array). | Fixed capacity (`128` slots); rejects submissions with `QUEUE_FULL` until transferred. |
| **3. Priority Scheduler** | **Array-Based Binary Max Heap** ([MaxHeap.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/MaxHeap.cpp)) | Sorted Array or Unsorted Array | $O(1)$ `peek()`, $O(\log m)$ `extractMax()` and `heapifyUp`/`heapifyDown`, compact cache-friendly array with implicit parent/child math (`(i-1)/2`, `2i+1`, `2i+2`), and dynamic doubling (`ensureCapacity`). Beats unsorted array's $O(m)$ extractMax and sorted array's $O(m)$ insert. | Searching by `jobID` (`indexOf`) is $O(m)$ linear scan, making `updatePriority()` (and the duplicate guard in `insert()`) $O(m)$. |
| **4. Audit Log** | **Singly Linked List with Tail Pointer** ([JobHistory.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/JobHistory.cpp)) | Head-only Singly Linked List or Dynamic Array | $O(1)$ `append()` at `tail_` preserving exact chronological completion order, unbounded growth with no array resizing/copying spikes. | $O(h)$ linear `search(jobID)` (mitigated because registry lookup uses `HashTable` in $O(1)$ avg) and extra pointer memory (`Node* next`) per entry. |

---

### 1.3 Core Algorithms & Pseudocode

#### A. Submit Job (`CloudFlowManager::submitJob`)
```text
FUNCTION submitJob(rawID, rawUser, rawDesc, priority, execTime):
    trim whitespace from rawID, rawUser, rawDesc
    IF validation fails (empty/length/chars, priority not in 1..10, execTime not in 1..60):
        RETURN failure(INVALID_*)
    IF registry.contains(jobID):          // O(1) avg via djb2 % 17
        RETURN failure(DUPLICATE_JOB_ID)
    IF queue.isFull():                    // O(1)
        RETURN failure(QUEUE_FULL)

    draft <- Job(jobID, userID, desc, priority, execTime, ++sequenceCounter)
    draft.status <- WAITING
    storedPtr <- registry.insert(draft)   // allocates Node, prepends to bucket chain
    IF NOT queue.enqueue(storedPtr):      // writes at (front + count) % 128
        registry.remove(jobID)            // atomic rollback!
        RETURN failure(QUEUE_FULL)
    RETURN success(storedPtr)
```

#### B. Transfer Queue to Scheduler (`transferIncomingToScheduler`)
```text
FUNCTION transferIncomingToScheduler():
    moved <- 0
    WHILE NOT queue.isEmpty():
        job <- queue.dequeue()            // O(1): read buffer[front], front = (front+1)%128
        job.status <- SCHEDULED
        heap.insert(job)                  // place at items[size], heapifyUp(size), ++size
        moved <- moved + 1
    RETURN moved
```

#### C. Max Heap `heapifyUp` & `extractMax` + `heapifyDown`
```text
FUNCTION higherPriority(a, b):
    IF a.priority != b.priority:
        RETURN a.priority > b.priority
    RETURN a.submissionSequence < b.submissionSequence   // FIFO tie-breaker

FUNCTION heapifyUp(index):
    WHILE index > 0:
        parent <- (index - 1) / 2
        IF NOT higherPriority(items[index], items[parent]):
            BREAK
        swap(items[index], items[parent])
        index <- parent

FUNCTION extractMax():
    IF size == 0: RETURN NULL
    top <- items[0]
    items[0] <- items[size - 1]
    items[size - 1] <- NULL
    size <- size - 1
    IF size > 0:
        heapifyDown(0)
    RETURN top

FUNCTION heapifyDown(index):
    LOOP:
        left <- 2 * index + 1
        right <- 2 * index + 2
        best <- index
        IF left < size AND higherPriority(items[left], items[best]):  best <- left
        IF right < size AND higherPriority(items[right], items[best]): best <- right
        IF best == index: BREAK
        swap(items[index], items[best])
        index <- best
```

#### D. Dynamic Priority Update (`MaxHeap::updatePriority`)
```text
FUNCTION updatePriority(jobID, newPriority):
    index <- indexOf(jobID)               // linear scan 0..size-1
    IF index < 0: RETURN false
    oldPriority <- items[index].priority
    items[index].priority <- newPriority
    IF newPriority > oldPriority:
        heapifyUp(index)                  // may violate parent invariant
    ELSE IF newPriority < oldPriority:
        heapifyDown(index)                // may violate child invariant
    RETURN true
```

#### E. Execution Tick (`CloudFlowManager::advanceTick`)
```text
FUNCTION advanceTick():
    tickCounter <- tickCounter + 1
    FOR each worker in [W1, W2, W3]:
        IF worker is busy:
            job <- worker.currentJob
            job.remainingTime <- job.remainingTime - 1
            IF job.remainingTime <= 0:
                job.status <- COMPLETED
                history.append(job)       // O(1) via tail_ pointer
                worker.release()          // currentJob <- NULL
```

---

### 1.4 Worked Dry Trace (All 4 Structures in One Example)

Use this exact trace on your slides (every hash bucket is verified against `djb2 % 17` in [HashTable.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/HashTable.cpp#L38-L44)):

**Scenario:** Start from an empty cluster (`tick = 0`, `sequenceCounter = 0`, `W1/W2/W3 = IDLE`).

1. **Submit 4 Jobs:**
   - `submitJob("J101", "u1", "Img", priority=5, ticks=2)` → `seq=1`, `djb2("J101") % 17 = 2`
   - `submitJob("J105", "u2", "PDF", priority=9, ticks=1)` → `seq=2`, `djb2("J105") % 17 = 6`
   - `submitJob("AUTH-3", "u3", "Audit", priority=5, ticks=3)` → `seq=3`, `djb2("AUTH-3") % 17 = 6` **(Collision!)**
   - `submitJob("J104", "u4", "TLS", priority=10, ticks=2)` → `seq=4`, `djb2("J104") % 17 = 5`
   - **State after Step 1:**
     - **HashTable (`count=4`, `collisions=1`):**
       - `[2] -> J101`
       - `[5] -> J104`
       - `[6] -> AUTH-3 -> J105` *(prepended at head in $O(1)$)*
     - **JobQueue (`front_=0, count_=4`):** `[0]:J101, [1]:J105, [2]:AUTH-3, [3]:J104` (all `WAITING`)
     - **MaxHeap:** empty

2. **Transfer Queue to Scheduler (`transferIncomingToScheduler`):**
   - Dequeues in FIFO order (`front_` advances `0 → 1 → 2 → 3 → 4`, `count_` drops to `0`) and inserts into `MaxHeap`:
     1. Insert `J101(p5,s1)` → `[ J101(5,s1) ]`
     2. Insert `J105(p9,s2)` at `[1]`: parent `[0]` is `J101(5,s1)`. `9 > 5` → **swap(1,0)** → `[ J105(9,s2), J101(5,s1) ]`
     3. Insert `AUTH-3(p5,s3)` at `[2]`: parent `[0]` is `J105(9,s2)`. `5 < 9` → stop → `[ J105(9,s2), J101(5,s1), AUTH-3(5,s3) ]`
     4. Insert `J104(p10,s4)` at `[3]`:
        - parent `[1]` is `J101(5,s1)` → `10 > 5` → **swap(3,1)** → `[ J105(9,s2), J104(10,s4), AUTH-3(5,s3), J101(5,s1) ]`
        - parent `[0]` is `J105(9,s2)` → `10 > 9` → **swap(1,0)** → **`[ J104(10,s4), J105(9,s2), AUTH-3(5,s3), J101(5,s1) ]`**

3. **Schedule Next Job Twice (`scheduleNextJob` × 2):**
   - **Call 1:** `extractMax()` returns root `J104(10,s4)`. Moves last element `J101(5,s1)` to `[0]`, `size=3`:
     - `heapifyDown(0)`: children are `[1]=J105(9,s2)` and `[2]=AUTH-3(5,s3)`. Best is `[1]=J105(9,s2)` → **swap(0,1)**.
     - Heap is now `[ J105(9,s2), J101(5,s1), AUTH-3(5,s3) ]`.
     - `W1` assigned `J104` (`RUNNING`, `remaining=2`).
   - **Call 2:** `extractMax()` returns root `J105(9,s2)`. Moves last element `AUTH-3(5,s3)` to `[0]`, `size=2`:
     - `heapifyDown(0)`: left child is `[1]=J101(5,s1)`. **Tie on priority 5!** Compare `submissionSequence`: `s1 < s3`, so `J101` beats `AUTH-3` → **swap(0,1)**!
     - Heap is now **`[ J101(5,s1), AUTH-3(5,s3) ]`** — proving the FIFO tie-breaker works.
     - `W2` assigned `J105` (`RUNNING`, `remaining=1`). `W3` remains `IDLE`.

4. **Dynamic Priority Update (`updatePriority("AUTH-3", 8)`):**
   - `indexOf("AUTH-3") = 1`. Priority changes `5 → 8` (increased).
   - `heapifyUp(1)`: parent `[0]=J101(5,s1)`. `8 > 5` → **swap(1,0)**.
   - Heap becomes **`[ AUTH-3(8,s3), J101(5,s1) ]`**.

5. **Advance Tick (`advanceTick`):**
   - `tickCounter_ = 1`.
   - `W1` (`J104`): `remainingTime` `2 → 1` (`RUNNING`, 50%).
   - `W2` (`J105`): `remainingTime` `1 → 0` → `status = COMPLETED`, `history.append(J105)` (`head_ = tail_ = Node(J105)`), `W2.release()` (`IDLE`).
   - Registry lookup `findJob("J105")` still returns `J105` in $O(1)$ average time with `status = COMPLETED` because `HashTable` still owns the `Job`.

---

### 1.5 Ready-to-Submit Test Table (Verified: `535/535 checks passed`)

All tests below are implemented in [tests.cpp](file:///home/hammad/code/dsa-ahmed/src/tests/tests.cpp) and verified via `make test` (`./build/bin/cloudflow_tests`).

| Test ID | Category | Test Function (`tests.cpp`) | Input / Action | Expected Result | Actual Result |
|---|---|---|---|---|---|
| **T01** | Normal (Queue) | `testQueueFifoOrder` | Enqueue `A`, `B`, `C`; `peek()`; dequeue 3×; dequeue again | Returns `A`, `B`, `C` in FIFO order; 4th dequeue returns `nullptr` | **PASS** — exact FIFO order, empty returns `nullptr` |
| **T02** | Boundary (Queue) | `testQueueCircularWrapAround` | Capacity-3 queue: enqueue `A,B,C`, enqueue `D` (full), dequeue `A,B`, enqueue `D,E` | 4th enqueue returns `false`; after wrap-around, `toVector()` is `[C, D, E]` | **PASS** — wrap-around indices accurate, `isFull()` true |
| **T03** | Normal (Heap) | `testHeapPriorityOrdering` | Insert `LOW(2)`, `HIGH(9)`, `MID(5)`, `TOP(10)`; extract all | Extraction order: `TOP`, `HIGH`, `MID`, `LOW`; next extract returns `nullptr` | **PASS** — strict max-heap order verified |
| **T04** | Boundary (Heap Tie-Break) | `testHeapEqualPrioritySubmissionOrder` | Insert `THIRD(p7,s12)`, `FIRST(p7,s10)`, `URGENT(p8,s13)`, `SECOND(p7,s11)` out of order | Extraction order: `URGENT`, `FIRST`, `SECOND`, `THIRD` | **PASS** — `submissionSequence` tie-breaker preserved |
| **T05** | Normal + Invalid (Heap) | `testHeapUpdatePriority` | Raise `A(3→10)` then lower `A(10→1)`; update `"MISSING"` | `A` becomes root (`index 0`), then drops below `C` and `B`; `"MISSING"` returns `false`; `extractionOrder()` does not mutate heap | **PASS** — `heapifyUp`, `heapifyDown`, and non-mutating preview verified |
| **T06** | Boundary (Empty Heap) | `testHeapEmptyBehaviour` | Call `extractMax()`, `peek()`, `toVector()`, `updatePriority("NOPE",4)` on empty heap | Returns `nullptr` / empty vector / `false`; no crash | **PASS** — all empty guards verified |
| **T07** | Normal + Collision (Hash) | `testHashTableCollisionHandling` | Insert 40 jobs into 5-bucket table (`JOB100..139`), remove middle node `"JOB105"`, search all | `collisions() > 0`; all 40 found before removal; after removing `JOB105`, remaining 39 still reachable | **PASS** — chaining & mid-chain pointer relinking verified |
| **T08** | Invalid Input & Duplicate | `testManagerSubmissionAndDuplicates` | Submit `J101` twice; submit priority `0`, ticks `0`, ID `"bad id"`, blank description `"   "` | Rejected with `DUPLICATE_JOB_ID`, `INVALID_PRIORITY`, `INVALID_EXECUTION_TIME`, `INVALID_JOB_ID`, `INVALID_DESCRIPTION`; registry/queue stay at size 1 | **PASS** — all invalid inputs rejected cleanly |
| **T09** | Boundary (Overflow Rollback) | `testManagerQueueOverflowRollback` | Fill queue to capacity `128`, submit 129th job `"OVERFLOW"` | Returns `QUEUE_FULL`; `findJob("OVERFLOW") == nullptr` (rollback keeps registry & queue consistent) | **PASS** — atomic rollback verified, `totalJobs() == 128` |
| **T10** | Boundary (All Workers Busy) | `testManagerSchedulingAndWorkers` | Schedule 3 jobs onto `W1,W2,W3`; call `scheduleNextJob()` a 4th time | Returns `NO_AVAILABLE_WORKER`; heap size unchanged | **PASS** — worker exhaustion does not mutate heap |
| **T11** | Normal + Invalid State | `testManagerJobFailure` | Fail `WAITING` job `F2`; schedule & fail `RUNNING` job `F1`; fail `F1` again; fail `"NOPE"` | `F2` rejected (`INVALID_STATE`); `F1` moves to `FAILED` + history & frees worker; repeat returns `INVALID_STATE`; `"NOPE"` returns `JOB_NOT_FOUND` | **PASS** — state machine & history append verified |
| **T12** | End-to-End Pipeline | `testManagerFullPipeline` & `testManagerResetAndDemoScenario` | Submit 4 jobs → transfer → schedule 3 → fail 1 → advance 6 ticks → schedule 4th → complete; test `loadDemoScenario()` + `reset()` | All counts, statuses, history order, and post-reset usability match expected state | **PASS** — **535/535 checks passed** |

---

### 1.6 Complexity Analysis (With Variable Definitions & Code-Accurate Worst Cases)

**Definitions:**
- $n$ = total jobs registered in `HashTable` (`registry_.count()`)
- $q$ = jobs currently in `JobQueue` ($q \le C = 128$)
- $m$ = jobs currently in `MaxHeap` ($m \le n$)
- $h$ = finished jobs in `JobHistory` ($h \le n$)
- $B$ = fixed hash table bucket count ($B = 17$), load factor $\alpha = n / B$
- $W$ = fixed worker count ($W = 3$)
- $L$ = length of a `jobID` string ($L \le 32$, bounded constant)

| Structure / Operation | Average Time | Worst-Case Time | Space | Derivation from Actual Code |
|---|---|---|---|---|
| **HashTable** `hashFunction(key)` | $O(L) = O(1)$ | $O(L) = O(1)$ | $O(1)$ | Loops over characters of `jobID` ($L \le 32$). |
| **HashTable** `search(id)` / `insert(job)` / `remove(id)` | $O(1 + \alpha)$ | **$O(n)$** | $O(1)$ aux | Jumps to `chains_[hash % 17]` and scans that chain. Worst case: all $n$ keys collide (or $n \gg 17$ with fixed $B=17$). Insert prepends in $O(1)$ after duplicate check. |
| **HashTable** `list()` | $O(B + n \log n)$ | $O(B + n \log n)$ | $O(n)$ | Collects all $n$ pointers and calls `std::sort` by `submissionSequence` ([HashTable.cpp:88-100](file:///home/hammad/code/dsa-ahmed/src/structures/HashTable.cpp#L88-L100)). |
| **JobQueue** `enqueue` / `dequeue` / `peek` | $O(1)$ | $O(1)$ | $O(1)$ aux | Direct array indexing with `(front_ + count_) % capacity_` and `(front_ + 1) % capacity_`. |
| **MaxHeap** `peek()` | $O(1)$ | $O(1)$ | $O(1)$ | Returns `items_[0]`. |
| **MaxHeap** `extractMax()` | $O(\log m)$ | $O(\log m)$ | $O(1)$ | Swaps root with last element, calls `heapifyDown(0)` traversing at most $\lfloor \log_2 m \rfloor$ levels. |
| **MaxHeap** `insert(job)` | $O(\log m)$ *(heapify)* / **$O(m)$ *(current code)*** | **$O(m)$** | $O(1)$ amortized | **Viva Goldmine:** `heapifyUp` is $O(\log m)$ and `ensureCapacity` doubles ($O(1)$ amortized), **but line 49 of [MaxHeap.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/MaxHeap.cpp#L49) calls `indexOf(job->jobID)`** as a defensive duplicate check, which is a linear $O(m)$ scan! |
| **MaxHeap** `updatePriority(id, p)` | $O(m)$ | $O(m)$ | $O(1)$ | Linear scan `indexOf(id)` ($O(m)$) + `heapifyUp` or `heapifyDown` ($O(\log m)$) $\Rightarrow O(m)$. |
| **MaxHeap** `extractionOrder()` | $O(m \log m)$ | $O(m \log m)$ | $O(m)$ | Copies heap array and simulates $m$ `extractMax()` calls (Heapsort-like preview). |
| **JobHistory** `append(job)` | $O(1)$ | $O(1)$ | $O(1)$ | Uses `tail_->next = node; tail_ = node;` ([JobHistory.cpp:31-32](file:///home/hammad/code/dsa-ahmed/src/structures/JobHistory.cpp#L31-L32)). |
| **JobHistory** `search(id)` | $O(h)$ | $O(h)$ | $O(1)$ | Traverses from `head_` to `nullptr`. |
| **Manager** `advanceTick()` | $O(W) = O(1)$ | $O(W) = O(1)$ | $O(W)$ | Loops over $W = 3$ workers; `history_.append()` is $O(1)$. |
| **Total Space Complexity** | — | — | **$O(n + B + C)$** | $n$ owned `Job` nodes in `HashTable` + $B=17$ bucket heads + $C=128$ queue slots + $O(m)$ heap pointer array + $O(h)$ history nodes $\Rightarrow \mathbf{O(n)}$ overall. |

---

### 1.7 Evaluation: Achievements, Limitations & Realistic Improvements

- **What It Achieves:**
  - Cleanly connects a real-world cloud scheduling workflow to **four purpose-built, hand-written C++17 data structures** with zero STL containers in the core domain.
  - Strict separation of concerns: `CloudFlowManager` is 100% decoupled from HTTP/JSON, verified by **535 automated unit checks**.
  - Memory-safe single ownership (`HashTable` owns `Job`s; no leaks, no dangling pointers, atomic rollback on queue overflow).
- **Honest Limitations:**
  1. **Fixed 17-bucket Hash Table:** No dynamic rehashing, so if $n$ grows to thousands of jobs, chain lengths grow linearly ($O(n)$).
  2. **$O(m)$ Linear Scan in `MaxHeap`:** Both `updatePriority()` and the defensive duplicate check in `insert()` scan `items_[]` linearly.
  3. **Potential Starvation of Low-Priority Jobs:** Because the Max Heap always picks the highest priority, a continuous stream of priority 8–10 jobs can starve priority 1–2 jobs indefinitely.
  4. **Fixed Queue Capacity (`128`) & Non-Preemptive Execution:** Bursts above 128 fail until transferred; urgent priority-10 jobs must wait for a worker to finish or fail.
- **Realistic Improvements (Pick 1–2 to Highlight):**
  1. **Indexed Binary Max Heap:** Maintain a `jobID -> heapIndex` hash map updated inside `swapAt(a, b)`. This drops `updatePriority()` from $O(m)$ to **$O(\log m)$** and `insert()` duplicate checks to **$O(1)$** (making `insert()` true $O(\log m)$).
  2. **Dynamic Rehashing in `HashTable`:** When load factor $\alpha = \text{count\_} / \text{bucketCount\_} > 0.75$, allocate a new prime-sized bucket array ($\approx 2B$) and **relink existing `Node*` pointers** into the new buckets (preserving every `Job*` memory address so non-owning pointers stay 100% valid!).
  3. **Priority Aging:** Increment effective priority of waiting jobs every $K$ ticks so low-priority jobs cannot starve.

---

## 2. Individual Viva Q&A Bank (Mapped to the 4 Viva Rubric Criteria)

### Criterion 1: Code & Data Structure Understanding (3 marks)

**Q1: Why does `HashTable` own the `Job` objects instead of each data structure storing its own copy of `Job`?**
> **Answer:** A single `Job` passes through `Queue → Heap → Worker → History` while remaining searchable in the Registry. If each structure stored a copy, decrementing `remainingTime` on a `Worker` or calling `updatePriority()` would leave stale copies in other structures. By having `HashTable::Node` own the `Job` at a fixed heap address and storing non-owning `Job*` pointers everywhere else, there is a single source of truth, zero copying overhead, and zero risk of double-`delete` (only `HashTable::clear()` / `~HashTable()` deletes `Job` objects).

**Q2: Why are the copy constructors and copy-assignment operators deleted (`= delete`) in `HashTable`, `JobQueue`, `MaxHeap`, and `JobHistory`?**
> **Answer:** All four classes manage raw heap memory (`Node** chains_`, `Job** buffer_`, `Job** items_`, `Node* head_`) with custom destructors (`Rule of Three/Five`). If default shallow copying were allowed, two instances would point to the same raw memory and double-free it on destruction. Deleting copy operations prevents accidental shallow copies at compile time.

**Q3: Look at `CloudFlowManager::reset()` ([CloudFlowManager.cpp:237-247](file:///home/hammad/code/dsa-ahmed/src/core/CloudFlowManager.cpp#L237-L247)). Does the order of `clear()` calls matter?**
> **Answer:** Yes! `workers_` are released and `queue_`, `heap_`, and `history_` are cleared **before** `registry_.clear()`. Although none of those `clear()` methods dereference `Job*`, clearing non-owning pointers first guarantees there is never even a brief window where dangling pointers exist before `registry_.clear()` frees the `Job` nodes.

**Q4: In `JobQueue`, why do you store `front_` and `count_` instead of `front_` and `rear_`?**
> **Answer:** With only `front_` and `rear_`, `front_ == rear_` is ambiguous — it could mean either empty or full (forcing you to waste 1 array slot or add a boolean flag). Tracking `front_` and `count_` lets us use **all 128 slots**, makes `isEmpty()` (`count_ == 0`), `isFull()` (`count_ == capacity_`), and `size()` (`count_`) trivial $O(1)$ checks, and computes the rear write slot cleanly as `(front_ + count_) % capacity_`.

**Q5: How does `MaxHeap` represent a binary tree in a flat array without `left`/`right` pointers?**
> **Answer:** Because a binary heap is always a **complete binary tree** (filled level by level from left to right), the parent and children of any index `i` (0-indexed) are found by pure arithmetic: `parent = (i - 1) / 2`, `left = 2 * i + 1`, `right = 2 * i + 2`. This avoids pointer overhead and improves CPU cache locality.

**Q6: Why does `HashTable::insert()` prepend new nodes at the head of the bucket chain instead of appending at the tail?**
> **Answer:** Each bucket only stores a `head` pointer (`chains_[bucket]`). Prepending (`node->next = chains_[bucket]; chains_[bucket] = node;`) takes $O(1)$ time without traversing the chain (after `search()` already verified uniqueness). Order within a bucket doesn't matter because `HashTable::list()` sorts by `submissionSequence` when ordered output is needed.

**Q7: Why does `HashTable` use `kDefaultBucketCount = 17` and `djb2` (`hash * 33 + ch`)?**
> **Answer:** `17` is a prime number, which reduces clustering when keys share common patterns (like `J101`, `J102`, `J103`), and it is small enough to visualize all buckets cleanly in the UI while still demonstrating real collisions (`AUTH-3` colliding with `J105` in bucket 6, `API-9` colliding with `J109` in bucket 10). `djb2` (`5381`, multiply by `33` via `(hash << 5) + hash`) is fast, deterministic, and distributes short alphanumeric ASCII strings well.

**Q8: Look at `CloudFlowManager::submitJob()` ([CloudFlowManager.cpp:102-106](file:///home/hammad/code/dsa-ahmed/src/core/CloudFlowManager.cpp#L102-L106)). Why is there a `registry_.remove(jobID)` rollback?**
> **Answer:** `submitJob` updates two structures (`registry_` and `queue_`). If `queue_.enqueue(stored)` fails, leaving the job in `registry_` would create an orphaned `WAITING` job that is never queued or scheduled. Calling `registry_.remove(jobID)` restores atomicity so the two structures stay consistent.

**Q9: In `MaxHeap::extractMax()`, why do we move the *last* element `items_[size_ - 1]` to `items_[0]` instead of promoting the larger child directly?**
> **Answer:** Moving the last element to index `0` immediately preserves the **complete binary tree shape** (no holes in the array). Then `heapifyDown(0)` restores the **heap-order property** in $O(\log m)$ swaps.

---

### Criterion 2: Tracing & Prediction Drills (3 marks)

Practice doing these on paper/whiteboard without looking at the answers first!

#### Drill 1: Circular Queue Wrap-Around
- **Prompt:** A `JobQueue` has `capacity_ = 4`, initially `front_ = 0, count_ = 0`. Trace: `enqueue(A)`, `enqueue(B)`, `enqueue(C)`, `dequeue()`, `dequeue()`, `enqueue(D)`, `enqueue(E)`, `enqueue(F)`. What are `front_`, `count_`, `buffer_[0..3]`, and the return values?
- **Answer:**
  1. `enqueue(A)` → slot `(0+0)%4=0`: `[A, _, _, _]`, `front=0, count=1`
  2. `enqueue(B)` → slot `(0+1)%4=1`: `[A, B, _, _]`, `front=0, count=2`
  3. `enqueue(C)` → slot `(0+2)%4=2`: `[A, B, C, _]`, `front=0, count=3`
  4. `dequeue()` → returns `A`, clears `[0]`, `front=(0+1)%4=1, count=2`: `[_, B, C, _]`
  5. `dequeue()` → returns `B`, clears `[1]`, `front=(1+1)%4=2, count=1`: `[_, _, C, _]`
  6. `enqueue(D)` → slot `(2+1)%4=3`: `[_, _, C, D]`, `front=2, count=2`
  7. `enqueue(E)` → slot `(2+2)%4=0` **(wrap-around!)**: `[E, _, C, D]`, `front=2, count=3`
  8. `enqueue(F)` → slot `(2+3)%4=1`: **`[E, F, C, D]`**, `front=2, count=4` (`isFull() == true`). Logical FIFO order via `physicalIndex(i)`: `C, D, E, F`.

#### Drill 2: Max Heap Insertion + Tie-Breaker + `extractMax`
- **Prompt:** Insert into an empty `MaxHeap`: `X(p=4, s=1)`, `Y(p=8, s=2)`, `Z(p=8, s=3)`, `W(p=9, s=4)`. Show the array after each insert, then after one `extractMax()`.
- **Answer:**
  1. Insert `X(4,1)` → `[ X(4,1) ]`
  2. Insert `Y(8,2)` at `[1]`, beats `X(4,1)` → swap(1,0) → `[ Y(8,2), X(4,1) ]`
  3. Insert `Z(8,3)` at `[2]`, parent `[0]=Y(8,2)`. Tie on `p=8`, `s=3` is NOT `< s=2` → no swap! → `[ Y(8,2), X(4,1), Z(8,3) ]`
  4. Insert `W(9,4)` at `[3]`, beats `[1]=X(4,1)` → swap(3,1); beats `[0]=Y(8,2)` → swap(1,0) → **`[ W(9,4), Y(8,2), Z(8,3), X(4,1) ]`**
  5. `extractMax()` returns `W(9,4)`. Move `X(4,1)` to `[0]`, `size=3`: `[ X(4,1), Y(8,2), Z(8,3) ]`.
     - `heapifyDown(0)`: left=`Y(8,2)`, right=`Z(8,3)`. Both have `p=8`, tie-breaker picks `Y(8,2)` (`s=2 < s=3`) → swap(0,1).
     - Final array: **`[ Y(8,2), X(4,1), Z(8,3) ]`**.

#### Drill 3: `updatePriority` Demotion (`heapifyDown`)
- **Prompt:** Starting from `[ Y(8,2), X(4,1), Z(8,3) ]`, call `updatePriority("Y", 2)`.
- **Answer:** `indexOf("Y") = 0`. `newPriority (2) < oldPriority (8)` → calls `heapifyDown(0)`. Children are `[1]=X(4,1)` and `[2]=Z(8,3)`. Best child is `Z(8,3)` → swap(0,2). Final array: **`[ Z(8,3), X(4,1), Y(2,2) ]`**.

#### Drill 4: Hash Table Separate Chaining Removal
- **Prompt:** Bucket 6 currently holds `chains_[6] -> C -> B -> A -> nullptr`. Trace `remove("B")` and `remove("C")`.
- **Answer:**
  - `remove("B")`: `previous = C`, `node = B`. Since `previous != nullptr`, sets `C->next = B->next` (which is `A`), `delete B`, `--count_`. Bucket 6 is now `C -> A -> nullptr`.
  - `remove("C")`: `previous = nullptr`, `node = C`. Since `previous == nullptr`, sets `chains_[6] = C->next` (which is `A`), `delete C`, `--count_`. Bucket 6 is now `A -> nullptr`.

---

### Criterion 3: Design & Complexity Reasoning (3 marks)

**Q1 (The Trap Question!): You claimed `MaxHeap::insert()` is $O(\log m)$, but look at line 49 of `MaxHeap.cpp` (`if (indexOf(job->jobID) >= 0) return;`). What is the *actual* worst-case complexity of your `insert()`?**
> **Answer:** Great catch — strictly speaking, because line 49 performs a linear `indexOf()` scan to defensively guard against duplicate job pointers, the current implementation of `MaxHeap::insert()` is **$O(m)$**, even though the core heap operation (`ensureCapacity` + `heapifyUp`) is **$O(\log m)$** amortized. In CloudFlow, `CloudFlowManager` already enforces uniqueness via the `HashTable` and state transitions (`WAITING → SCHEDULED`), so removing that redundant scan (or replacing it with an index hash map) immediately restores true **$O(\log m)$** insertion.

**Q2: Why didn't you use a single Balanced BST (like an AVL tree) instead of both a `HashTable` and a `MaxHeap`?**
> **Answer:** They index jobs by **two completely different keys**: the Registry indexes by string `jobID` (needing $O(1)$ average exact-match lookup across *all* statuses, including completed/failed), while the Scheduler orders only *active `SCHEDULED`* jobs by `(priority, submissionSequence)` (needing $O(1)$ peek of max). A single BST can only sort by one key; using two specialized structures keeps each responsibility clean and matches real scheduler architectures.

**Q3: What is the worst-case time complexity of `HashTable::search()`, and when does it happen?**
> **Answer:** **$O(n)$**. It occurs either if a pathological set of keys all hash to the same bucket (forming one chain of length $n$), or because `bucketCount_` is fixed at `17` without dynamic rehashing — if $n$ grows very large, the average chain length $\alpha = n / 17$ grows linearly with $n$.

**Q4: Why is `JobHistory` a singly linked list with a `tail_` pointer instead of a standard singly linked list or a `std::vector`?**
> **Answer:** A head-only singly linked list would require $O(h)$ traversal to append at the end (or would store newest-first instead of chronological order). Adding `tail_` makes `append()` **$O(1)$** while preserving oldest-first chronological order. Compared to a dynamic array, a linked list grows unboundedly with zero reallocation/copy pauses.

**Q5: What is the complexity of `transferIncomingToScheduler()` when there are $q$ jobs in the queue and $m$ jobs already in the heap?**
> **Answer:** Each of the $q$ jobs is dequeued in $O(1)$ and inserted into the heap. With standard $O(\log(m+q))$ heap insertion, that is **$O(q \log(m+q))$** (or $O(q(m+q))$ in the current code due to the defensive `indexOf` guard in `MaxHeap::insert`).

**Q6: Why does `MaxHeap::extractionOrder()` take $O(m \log m)$ time and $O(m)$ extra space?**
> **Answer:** Because a Max Heap is only *partially* ordered (the root is the maximum, but the array itself is not fully sorted). To preview the exact order in which jobs will be scheduled without mutating the live heap, `extractionOrder()` copies the $m$ pointers ($O(m)$ space) and performs $m$ simulated `extractMax()` + `heapifyDown` steps ($O(m \log m)$ time — effectively Heapsort).

---

### Criterion 4: Adaptation & Problem-Solving (3 marks)

If the examiner asks *"How would you modify your solution to support X?"*, use these clean, concrete designs:

#### Adaptation 1: Cancel / Remove a `SCHEDULED` job from the Max Heap
- **Problem:** A user wants to cancel a job that is still in the `MaxHeap` (`SCHEDULED`), not just `RUNNING`.
- **Solution:**
  1. Look up `job = registry_.search(jobID)` ($O(1)$ avg). Verify `job->status == SCHEDULED`.
  2. Add `MaxHeap::remove(jobID)`:
     - Find `idx = indexOf(jobID)` ($O(m)$, or $O(1)$ with an index map).
     - Swap `items_[idx]` with `items_[size_ - 1]`, decrement `size_`.
     - **Edge case!** If `idx == size_` (we removed the last element), we are done. Otherwise, the replacement element moved into `idx` might be *greater* than its parent OR *smaller* than its children — so call **`heapifyUp(idx)` AND `heapifyDown(idx)`** (whichever direction violates the heap property will execute; the other exits immediately in 1 comparison).
  3. Set `job->status = FAILED` (or a new `CANCELLED` enum value) and `history_.append(job)`.
- **Complexity:** $O(m)$ with linear scan, or $O(\log m)$ with an index map.

#### Adaptation 2: Make `MaxHeap::updatePriority()` $O(\log m)$ instead of $O(m)$
- **Solution (Indexed Binary Heap):**
  1. Store an auxiliary hash map `posByID` mapping `jobID -> int heapIndex` (or store `int heapIndex = -1` directly inside `struct Job` — even simpler and **$O(1)$ with zero extra hash lookups**!).
  2. Update `heapIndex` inside `insert()`, `swapAt(a, b)`, and `extractMax()` (resetting to `-1` when extracted).
  3. In `updatePriority(jobID, newPriority)`: get `Job*` from `registry_.search(jobID)` in $O(1)$ avg, read `int idx = job->heapIndex` in $O(1)$, update priority, and run `heapifyUp(idx)` or `heapifyDown(idx)` in $O(\log m)$.
  4. **Edge case:** Always set `job->heapIndex = -1` on `extractMax()` and `clear()` so a job outside the heap is never mistakenly heapified.

#### Adaptation 3: Add Dynamic Rehashing to `HashTable` without Breaking `Job*` Pointers
- **Problem:** Keep `search()` at $O(1)$ average even when $n$ grows to 10,000+ jobs, **without invalidating any `Job*` pointer** held by `JobQueue`, `MaxHeap`, `Worker`, or `JobHistory`.
- **Solution:**
  1. In `HashTable::insert()`, check if `(count_ + 1) * 4 > bucketCount_ * 3` ($\alpha > 0.75$).
  2. Pick `newBucketCount = nextPrime(bucketCount_ * 2)` and allocate `Node** newChains = new Node*[newBucketCount]{}`.
  3. **Crucial step:** Do NOT allocate new `Node`s! Traverse every existing `Node* node` in old `chains_`, recompute `b = hash(node->job.jobID) % newBucketCount`, and **relink the exact same `Node*` pointer** to the head of `newChains[b]`.
  4. `delete[] chains_; chains_ = newChains; bucketCount_ = newBucketCount;`.
- **Why this is a 3/3 answer:** Because the `Node`s never change heap addresses, every non-owning `Job*` pointer in the entire application remains 100% valid! Amortized insert remains $O(1)$.

#### Adaptation 4: Prevent Starvation of Low-Priority Jobs (Priority Aging)
- **Solution:**
  1. Add `int waitTicks = 0;` to `Job` (or compute effective priority using `tickCounter_ - job->scheduledAtTick`).
  2. Every $K$ ticks (e.g., $K = 5$), boost the priority of `SCHEDULED` jobs by `+1` (capped at `10`), or sort by `effectivePriority = min(10, priority + (currentTick - enteredHeapTick) / K)`.
  3. **Edge case:** If effective priority changes dynamically over time, the heap order may drift unless you either rebuild the heap in $O(m)$ (Floyd's bottom-up `buildHeap`) every $K$ ticks or store a static key `priority * K - enteredHeapTick` which never needs re-heapifying! *(Mentioning the static linear-key trick `score = priority * K - enteredTick` is an instant wow-factor answer!)*

#### Adaptation 5: Preemptive Scheduling (Urgent Job Preempts a Running Worker)
- **Solution:**
  1. In `scheduleNextJob()`, if all workers are busy (`firstAvailableWorker() == nullptr`), find the running worker with the **lowest-priority** `currentJob`.
  2. If `heap_.peek()->priority > lowestWorker->currentJob()->priority`:
     - Evict `victim = lowestWorker->release()`, set `victim->status = SCHEDULED` (preserving its remaining `remainingTime`!), and `heap_.insert(victim)`.
     - Extract `urgent = heap_.extractMax()`, set `urgent->status = RUNNING`, and `lowestWorker->assign(urgent)`.
  3. **Edge case:** Guard against thrashing on equal priority (strictly `>`, not `>=`).

#### Adaptation 6: Make `JobHistory` Bounded (Keep Only Last $K$ Jobs in $O(1)$)
- **Solution:**
  1. In `JobHistory::append(job)`, if `size_ == K`:
     - Pop from `head_` in **$O(1)$**: `Node* old = head_; head_ = head_->next; delete old; --size_;` (if `head_ == nullptr`, also set `tail_ = nullptr`).
  2. Append the new node at `tail_` in $O(1)$.
  3. Note that `delete old` only deletes the history `Node`, NOT the `Job` (which is still owned by `HashTable`).

---

## 3. Presentation Slide Deck Blueprint & Live Demo Script

### Recommended 11-Slide Structure (Split Evenly Between 2 Members)

| Slide | Title | Owner | Key Content to Show |
|---|---|---|---|
| **1** | Title & Problem Motivation | Member A | CloudFlow overview, real cloud scheduling problem (bursty arrivals, priority, finite workers, audit log), inspiration (Kubernetes/Slurm/AWS Batch). |
| **2** | Problem Specification & Boundaries | Member A | Inputs, outputs, validation rules (`1..10`, `1..60`), 3 workers, discrete ticks, no STL containers in core DSAs. |
| **3** | Architecture & Single Ownership | Member A | 5-stage pipeline diagram (`HashTable` owns `Job`s → `JobQueue` → `MaxHeap` → `Workers` → `JobHistory` holding `Job*`). |
| **4** | DSA Selection & Comparisons | Member A | The 4-row comparison table (Chosen vs. Alternative + Benefit + Limitation). |
| **5** | Core Algorithms & Pseudocode | Member B | `submitJob` rollback, circular index math, `heapifyUp`/`heapifyDown` + `higherPriority` tie-breaker, `tail_` append. |
| **6** | Worked Dry Trace (Part 1 & 2) | Member B | The 4-job trace (`J101`, `J105`, `AUTH-3`, `J104`) showing bucket 6 collision, heap swaps, tie-break, `updatePriority`, and tick completion. |
| **7** | Live Demo | Both | Run `./run.sh --demo` and walk through the 5 tabs (script below). |
| **8** | Testing Evidence | Member B | Summary of the 12-row Test Table + screenshot/terminal output of `make test` (`535/535 checks passed`). |
| **9** | Time & Space Complexity | Member A | Complexity table defining $n, m, q, h, B, W$, explicitly noting average vs. worst-case (including fixed $B=17$ and `MaxHeap::indexOf`). |
| **10** | Evaluation, Limitations & Improvements | Member B | Achievements, 3 honest limitations, and concrete improvements (Indexed Heap + Relink-in-Place Rehashing + Priority Aging). |
| **11** | Contributions, Sources & AI Declaration | Both | Member split, references, AI declaration, compile/run commands. |

### 2-Minute Live Demo Script
1. **Launch:** `./run.sh --test --demo` (shows `535/535 checks passed` in terminal, then opens `http://127.0.0.1:8080`).
2. **Dashboard:** Point out live pipeline counts (10 registered, 2 waiting, 4 scheduled, 2 running, 1 idle worker, 2 history).
3. **Job Registry:** Show the 17-bucket grid highlighting the real collisions in **bucket 6 (`AUTH-3 -> J105`)** and **bucket 10 (`API-9 -> J109`)**. Search `"J105"` to demonstrate $O(1)$ lookup.
4. **Incoming Queue:** Show `FRONT -> J109 -> API-9 -> REAR`, click **Transfer to scheduler** to drain FIFO into the Max Heap.
5. **Priority Scheduler:** Show the live SVG Max Heap tree. Change a low-priority leaf to `10` and click **Save** to show `heapifyUp` moving it straight to root `[0]`. Click **Schedule next job** to pop root into idle `W2`.
6. **Workers & Job History:** Click **Advance execution tick** to watch `remainingTime` decrement and completed jobs append to the `HEAD -> ... -> TAIL · NULL` linked list. Click **Mark as failed** on a running job to show failure handling + audit logging.

---

## 4. Submission Support Templates

### Build & Run Instructions (Include in Submission)
```bash
# Quick build, run all 535 unit test checks, and start with demo scenario (Linux/macOS):
./run.sh --test --demo

# Or using Make:
make test      # builds and runs ./build/bin/cloudflow_tests
make demo      # starts server on http://127.0.0.1:8080 with preloaded demo

# Or using CMake (Windows / macOS / Linux):
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/bin/cloudflow --demo
```

### Contribution, Sources & AI Assistance Statement (Template — Fill In Your Names)
> **Team Contributions:**
> - **[Member 1 Name]:** Problem definition, `HashTable` and `JobQueue` implementation, complexity analysis, slides 1–4 & 9.
> - **[Member 2 Name]:** `MaxHeap`, `JobHistory`, `Worker`, and `CloudFlowManager` orchestration, unit test suite (`tests.cpp`), dry trace, slides 5–8 & 10.
> - **Joint work:** Integration testing, web visualization wiring, live demo rehearsal, and full code review so both members understand every component.
>
> **External Sources & Libraries:**
> - Problem inspired by batch/cloud job scheduling concepts (Kubernetes Job Queue, Slurm, AWS Batch).
> - `djb2` string hash algorithm (Dan Bernstein).
> - Vendored header-only libraries in `third_party/` used *only* for the optional HTTP/JSON transport layer (not for any assessed DSA): `cpp-httplib` and `nlohmann/json`.
>
> **AI Assistance Declaration:**
> - AI tools were used to assist with boilerplate HTTP/frontend visualization code, drafting edge-case unit tests, and reviewing presentation/viva preparation materials.
> - All core C++ data structures (`HashTable`, `JobQueue`, `MaxHeap`, `JobHistory`) and business logic were reviewed line-by-line, traced manually, and verified against the 535-check automated test suite (`make test`). Both team members can independently explain, trace, and modify all submitted code.
