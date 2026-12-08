At its core, **CloudFlow** simulates how a cloud compute cluster manages incoming work:

1. Users submit jobs (`Job` records with an ID, priority `1–10`, and execution duration `1–60` ticks).
2. Jobs arrive faster than workers can run them, so they pass through a **staging pipeline**.
3. Only **3 simulated workers** (`W1`, `W2`, `W3`) can execute jobs at any moment.
4. Once a job finishes (or fails), it leaves active scheduling and becomes part of an immutable audit log.

Every stage of that pipeline is powered by one specific hand-written data structure in C++, and **every button in the UI directly triggers one operation on those structures**.

---

## 1. The Core Problem: Who Owns the Data?

In C++, a single `Job` moves across multiple stages (Queue → Heap → Worker → History) and must always be searchable by ID.
If you copied the `Job` object into each structure, updating a job's priority or remaining ticks in one place would leave stale copies everywhere else.

CloudFlow solves this with **Single Ownership + Non-Owning Pointers** ([Job.h](file:///home/hammad/code/dsa-ahmed/src/models/Job.h#L1-L4)):
- The **Hash Table** allocates and **owns** every `Job` node in memory (each `Node` lives at a fixed heap address and is never moved).
- The **Circular Queue**, **Max Heap**, **Workers**, and **Singly Linked List** only hold **pointers (`Job*`)** to that single `Job` object.
- When a `Worker` decrements `job->remainingTime` or a user updates `job->priority`, every view immediately sees the updated job without copying or syncing structs.

---

## 2. Step-by-Step DSA Walkthrough (Mapped to Every UI Button)

### Stage 1: Registration & `O(1)` Lookup — **Hash Table (Separate Chaining)**
**Files:** [HashTable.h](file:///home/hammad/code/dsa-ahmed/src/structures/HashTable.h), [HashTable.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/HashTable.cpp)

#### What it represents in the app
The **Job Registry** — the master database of every job ever submitted (whether currently waiting, scheduled, running, completed, or failed).

#### How the DSA works from the ground up
- An array of **17 buckets** (`chains_`, `kDefaultBucketCount = 17`, a prime number to spread keys evenly).
- **Hash function (`djb2`):** Turns a string `jobID` into an integer bucket index `0..16`:
  ```text
  hash = 5381
  for each character ch in jobID:
      hash = (hash * 33) + ch
  bucketIndex = hash % 17
  ```
- **Collision handling (Separate Chaining):** If two different job IDs hash to the same bucket (for example, in `--demo` mode, `J105` and `AUTH-3` both land in bucket `6`, and `J109` and `API-9` both land in bucket `10`), each bucket stores a **linked list of `Node`s**.
- **Insertion:** Computes `hashFunction(jobID)`, scans that short bucket chain to reject duplicates, then **prepends** the new `Node` to the head of the bucket's chain in **$O(1)$** time.

#### How UI buttons map to the Hash Table
- **Submit Job → `Submit job` / `Load sample jobs`**:
  1. Calls `HashTable::search(jobID)` to guarantee uniqueness (if found → rejects with duplicate error).
  2. Calls `HashTable::insert(job)` to allocate and own the `Job`.
  3. Passes the returned `Job*` pointer into the incoming queue (if the queue is full, rolls back with `HashTable::remove(jobID)`).
- **Job Registry → `Search` (`Search by job ID`)**:
  - Calls `HashTable::search(jobID)` — jumps directly to `chains_[djb2(jobID) % 17]` in **$O(1)$ average time** instead of scanning all jobs linearly.
- **Job Registry → `Hash table buckets` grid**:
  - Calls `HashTable::buckets()` and visualizes all 17 buckets and their linked chains (`[6] -> AUTH-3 -> J105`), showing exact load factor (`jobs / 17`) and collision count.

---

### Stage 2: Arrival Buffering — **Circular Array FIFO Queue**
**Files:** [JobQueue.h](file:///home/hammad/code/dsa-ahmed/src/structures/JobQueue.h), [JobQueue.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/JobQueue.cpp)

#### What it represents in the app
The **Incoming Queue** — a staging buffer holding newly submitted jobs (`status = WAITING`) in the exact order they arrived, before the scheduler prioritizes them.

#### How the DSA works from the ground up
- Uses a fixed-size array of **128 pointer slots** (`buffer_`, `kDefaultCapacity = 128`).
- **Why circular instead of a normal array?** In a naive array queue, `dequeue()` from index `0` forces you to shift all remaining elements left ($O(n)$). A circular buffer avoids shifting by tracking two integers:
  - `front_`: index of the oldest item.
  - `count_`: how many items are currently in the queue.
- **Wrap-around arithmetic:**
  - `enqueue(job)` writes at `(front_ + count_) % 128` and increments `count_` → **$O(1)$**.
  - `dequeue()` reads `buffer_[front_]`, sets `front_ = (front_ + 1) % 128`, and decrements `count_` → **$O(1)$**.
  - `physicalIndex(i) = (front_ + i) % 128` lets the UI read logical FIFO order (`FRONT` to `REAR`) without modifying the queue.

#### How UI buttons map to the Incoming Queue
- **Submit Job → `Submit job` / `Load sample jobs`**:
  - After registering in the Hash Table, calls `JobQueue::enqueue(jobPtr)` at the `REAR`.
- **Incoming Queue → `Transfer to scheduler`** (and Dashboard → **`Transfer queue`**):
  - Loops `while (!queue_.isEmpty())`: calls `JobQueue::dequeue()` from the `FRONT` in strict FIFO order, changes `job->status` from `WAITING` to `SCHEDULED`, and calls `MaxHeap::insert(jobPtr)`.

---

### Stage 3: Priority Scheduling — **Array-Based Binary Max Heap**
**Files:** [MaxHeap.h](file:///home/hammad/code/dsa-ahmed/src/structures/MaxHeap.h), [MaxHeap.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/MaxHeap.cpp), [Job.h](file:///home/hammad/code/dsa-ahmed/src/models/Job.h#L79-L85)

#### What it represents in the app
The **Priority Scheduler** — decides which `SCHEDULED` job runs next when a worker becomes free.

#### How the DSA works from the ground up
- A **complete binary tree** packed into a contiguous dynamic array `Job** items_` (initial capacity `16`, doubles on overflow) with **no node pointers needed**:
  - Root (maximum-priority job) is always at **index `0`**.
  - For any node at index `i`:
    - `parent = (i - 1) / 2`
    - `leftChild = 2 * i + 1`
    - `rightChild = 2 * i + 2`
- **Heap Property (`higherPriority(a, b)`):** Every parent must beat both its children:
  1. Higher `priority` (`10` down to `1`) wins.
  2. **Tie-breaker:** If two jobs have the same priority, the one with the smaller `submissionSequence` (submitted earlier) wins — preventing starvation of older equal-priority jobs.
- **Core operations:**
  - `insert(job)` — places `job` at `items_[size_]` and runs **`heapifyUp`** (swaps upward with `parent` until the heap property holds) → **$O(\log n)$**.
  - `extractMax()` — returns `items_[0]` (the root), moves the last element `items_[size_ - 1]` to index `0`, shrinks `size_`, and runs **`heapifyDown`** (swaps downward with the higher-priority child until restored) → **$O(\log n)$**.
  - `updatePriority(jobID, newPriority)` — finds the job in `items_` ($O(n)$ linear scan), updates `job->priority`, and restores the heap property: calls **`heapifyUp`** if priority increased, or **`heapifyDown`** if priority decreased → **$O(n)$**.
  - `extractionOrder()` — copies the array and repeatedly simulates `extractMax()` on the copy so the UI can preview exact scheduling order without mutating the real heap.

#### How UI buttons map to the Priority Scheduler
- **Incoming Queue → `Transfer to scheduler`**:
  - Triggers repeated `MaxHeap::insert()` + `heapifyUp()`, building the tree you see in **Max heap tree** and **Heap array**.
- **Priority Scheduler → `Schedule next job`** (and Dashboard → **`Schedule next`**):
  - Calls `MaxHeap::extractMax()` ($O(\log n)$) to pop the root (`index 0`), changes `job->status` to `RUNNING`, and assigns that `Job*` to the first free `Worker` (`W1` → `W2` → `W3`).
- **Priority Scheduler → `Save` (inline priority input in Heap Array)**:
  - Calls `MaxHeap::updatePriority(jobID, newPriority)`. Watching the **Max heap tree** after clicking `Save` directly demonstrates `heapifyUp` (raising a leaf to root) or `heapifyDown` (demoting the root).

---

### Stage 4: Execution & Simulation Clock — **Workers (`W1`, `W2`, `W3`)**
**Files:** [Worker.h](file:///home/hammad/code/dsa-ahmed/src/core/Worker.h), [Worker.cpp](file:///home/hammad/code/dsa-ahmed/src/core/Worker.cpp), [CloudFlowManager.cpp](file:///home/hammad/code/dsa-ahmed/src/core/CloudFlowManager.cpp#L188-L235)

#### What it represents in the app
A fixed pool of **3 parallel execution slots** (`kWorkerCount = 3`). Each `Worker` simply holds a single `Job* currentJob_` (`nullptr` when idle).

#### How UI buttons map to Workers
- **Workers → `Advance execution tick`** (and Dashboard → **`Advance tick`**):
  - Increments `tickCounter_`.
  - For each busy worker, decrements `job->remainingTime` by `1`.
  - If `remainingTime` reaches `0`: marks `job->status = COMPLETED`, appends `job*` to `JobHistory`, and sets `worker.release()` (`currentJob_ = nullptr`) so the worker is free for the next `extractMax()`.
- **Workers → `Mark as failed`**:
  - Immediately calls `worker.release()`, sets `job->status = FAILED`, and appends `job*` to `JobHistory` — leaving the job intact inside the `HashTable` so registry lookups still report it as `FAILED`.

---

### Stage 5: Audit Log — **Singly Linked List with Tail Pointer**
**Files:** [JobHistory.h](file:///home/hammad/code/dsa-ahmed/src/structures/JobHistory.h), [JobHistory.cpp](file:///home/hammad/code/dsa-ahmed/src/structures/JobHistory.cpp)

#### What it represents in the app
The **Job History** — an append-only, unbounded log of every finished (`COMPLETED` or `FAILED`) job in exact chronological completion order.

#### How the DSA works from the ground up
- Each node holds `Job* job` and `Node* next`.
- Maintains **both `head_` and `tail_` pointers**.
- **Why keep `tail_`?** In a standard singly linked list with only `head_`, appending at the end requires walking all nodes ($O(n)$). With `tail_`, `JobHistory::append(job)` simply sets `tail_->next = node; tail_ = node;` in **$O(1)$** time while preserving oldest-first order (`HEAD` → `TAIL`).
- **Why linked list instead of circular array?** History grows indefinitely over the cluster's lifetime without a fixed cap or array reallocations.

#### How UI interactions map to Job History
- Triggered automatically whenever **`Advance execution tick`** completes a job or **`Mark as failed`** aborts a job (`JobHistory::append(jobPtr)`).
- **Job History tab**: traverses `head_` → `next` → `nullptr` to render both the visual linked-list chain (`HEAD → ... → TAIL · NULL`) and the chronological table.

---

## 3. Global Demo & Reset Buttons (How They Exercise All 4 Structures)

- **`Demo scenario`** (top bar, or `--demo` on startup) runs `CloudFlowManager::loadDemoScenario()` ([CloudFlowManager.cpp](file:///home/hammad/code/dsa-ahmed/src/core/CloudFlowManager.cpp#L251-L286)), executing real submissions, transfers, schedules, a failure, and a tick so you immediately have:
  - **10 jobs** owned by the **Hash Table** (including 2 real collisions in buckets `6` and `10`),
  - **2 jobs** waiting in the **Circular FIFO Queue**,
  - **4 jobs** forming a 3-level **Max Heap** tree,
  - **2 busy workers** + **1 idle worker** (so `Schedule next` and `Advance tick` are both ready to demo),
  - **2 nodes** (`1 FAILED`, `1 COMPLETED`) in the **Job History** singly linked list.
- **`Reset`** (top bar) calls `CloudFlowManager::reset()`, releasing all 3 workers and calling `clear()` on the Queue, Heap, History, and Hash Table (properly freeing all `Node`s without leaks) so you can start a live walkthrough from an empty state.
