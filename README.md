# CloudFlow — simulated cloud job scheduler (C++17 + web GUI)

CloudFlow is a local cloud job management simulation. A C++17 HTTP server owns the whole
scheduling domain (four hand written data structures, three simulated workers) and serves a
vanilla HTML/CSS/JS dashboard from the same port. All state, ordering and validation happens in
C++; the browser only renders JSON from the REST API.

## Data structures (all hand written, no STL containers)

| Structure | File | Purpose |
|---|---|---|
| Circular array FIFO queue | `src/structures/JobQueue.*` | Incoming jobs, `enqueue/dequeue/peek/isEmpty/isFull/display` |
| Array based max heap | `src/structures/MaxHeap.*` | Priority scheduler, `insert/extractMax/peek/heapifyUp/heapifyDown/updatePriority/display` |
| Separate-chaining hash table | `src/structures/HashTable.*` | Job registry and the single owner of every `Job`, `insert/search/remove/hashFunction/display` |
| Singly linked list with tail pointer | `src/structures/JobHistory.*` | Completed / failed jobs, `append/search/display/isEmpty` |

Ownership: the hash table owns `Job` objects (one node per job, never moved). The queue, the heap,
the history list and the workers hold non-owning `Job*`, so no dangling pointers and no double
deletes are possible.

## Requirements

- A C++17 compiler (MSVC 2019+, GCC 9+, Clang 10+)
- CMake 3.16+
- No Node.js, no frontend build step, no database

`cpp-httplib` and `nlohmann/json` are header-only and **vendored in `third_party/`**, so the build
works offline. To download them with CMake instead, configure with
`-DCLOUDFLOW_FETCH_DEPENDENCIES=ON`.

## Build & run

### Quick start (Linux / macOS with `g++` + `make`)

```bash
./run.sh --demo        # builds, preloads a multi-stage demo scenario, and starts the server
# or using Make directly:
make test              # build and run unit tests
make demo              # run with the preloaded demo scenario
make run               # run with an empty state
```

Options for `./run.sh`:

```text
./run.sh [--demo] [--port <port>] [--host <host>] [--test] [--rebuild]
```

### CMake (Windows / macOS / Linux)

```bash
# Windows (PowerShell / cmd)
cmake -S . -B build
cmake --build build --config Release
build\bin\cloudflow.exe            # all generator configurations write to build\bin

# Linux / macOS
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/cloudflow
```

Then open **http://127.0.0.1:8080**.

Command line options:

```text
cloudflow [--port <port>] [--host <host>] [--frontend <dir>] [--demo]
```

The binary finds `frontend/` automatically (it is compiled in as
`CLOUDFLOW_FRONTEND_DIR`); override it with `--frontend` or the `CLOUDFLOW_FRONTEND_DIR`
environment variable.

## Tests

```bash
ctest --test-dir build --output-on-failure
# or directly
./build/bin/cloudflow_tests
```

The suite covers submission, duplicate rejection, FIFO order and wrap-around, heap priority
ordering, equal-priority submission order, empty queue/heap behaviour, hash-table collisions and
search, worker availability, completion, failure and priority updates. It never touches the HTTP
server or the frontend.

## REST API

Every response is `{"success": true, "data": ...}` or
`{"success": false, "error": {"code": "...", "message": "..."}}`.

| Method | Endpoint | Purpose |
|---|---|---|
| GET | `/api/health` | Health check |
| GET | `/api/dashboard` | Totals, workers, pipeline, priority distribution, registry stats, activity |
| GET | `/api/jobs` | List every registered job |
| POST | `/api/jobs` | Submit a job (`jobID`, `userID`, `description`, `priority` 1–10, `executionTime` 1–60) |
| GET | `/api/jobs/{id}` | Hash-table lookup (also returns queue/heap/history/worker position) |
| PATCH | `/api/jobs/{id}/priority` | Update priority and restore heap order |
| POST | `/api/jobs/{id}/fail` | Mark a running job as failed |
| GET | `/api/queue` | Incoming FIFO order |
| POST | `/api/queue/transfer` | Move all queued jobs into the max heap |
| GET | `/api/scheduler` | Heap array, max element and simulated `extractMax()` order |
| POST | `/api/scheduler/next` | Assign the maximum-priority job to a free worker |
| GET | `/api/workers` | Worker cards state |
| POST | `/api/execution/tick` | Advance execution by one tick |
| GET | `/api/history` | Completed and failed jobs in linked-list order |
| POST | `/api/demo` | Reset and preload a multi-stage demo scenario |
| POST | `/api/reset` | Clear all data structures and reset tick counter |

Status codes: `400` invalid input, `404` unknown job, `409` duplicate ID / empty heap / busy
workers / invalid state transition, `500` unexpected error.

## Workflow

1. Submit a job → validated, registered in the hash table, enqueued (status `WAITING`).
2. Transfer the queue → jobs enter the max heap (status `SCHEDULED`).
3. Schedule next → `extractMax()` picks highest priority (ties: earliest submission) and assigns
   a free worker (status `RUNNING`).
4. Advance tick → every running job loses one tick; jobs reaching zero become `COMPLETED` and go
   to history. A running job can be marked `FAILED` instead.
5. The dashboard, heap tree and every table are rendered from backend responses only.

## Presentation demo guide

1. Start with `./run.sh --test --demo` (or click **Demo scenario** in the top bar) to show all four data structures populated simultaneously.
2. **Dashboard**: show live counts, pipeline stages, worker slots, hash table load factor, and use the quick pipeline buttons (**Transfer queue**, **Schedule next**, **Advance tick**).
3. **Incoming Queue**: show the circular FIFO buffer (`FRONT → ... → REAR`) and transfer queued jobs to the priority scheduler.
4. **Priority Scheduler**: show the live SVG **Max Heap** binary tree, simulated `extractMax()` order, and inline priority updates (`heapifyUp` / `heapifyDown`).
5. **Workers**: advance execution ticks to complete jobs or trigger **Mark as failed** to test failure handling.
6. **Job Registry**: inspect the 17-bucket **Hash Table** separate-chaining grid (highlighting collisions) and perform `O(1)` lookup by Job ID.
7. **Job History**: show the **Singly Linked List** (`HEAD → ... → TAIL · NULL`) preserving completion/failure order.
8. Click **Reset** in the top bar at any time to clear all state and demonstrate submitting fresh jobs via **Submit Job** → **Load sample jobs**.

## Project layout

```text
CloudFlow/
├── CMakeLists.txt
├── Makefile
├── run.sh
├── src/
│   ├── main.cpp
│   ├── models/Job.h
│   ├── structures/  JobQueue, MaxHeap, HashTable, JobHistory (.h/.cpp)
│   ├── core/        Worker, CloudFlowManager (.h/.cpp)
│   ├── server/      ApiServer (.h/.cpp) — cpp-httplib routes + static files
│   └── tests/       tests.cpp — core unit tests
├── frontend/
│   ├── index.html
│   ├── css/style.css
│   ├── js/api.js, js/app.js
│   └── assets/favicon.svg
└── third_party/     httplib.h, json.hpp
```
