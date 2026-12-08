#include "server/ApiServer.h"

#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "httplib.h"
#include "json.hpp"

namespace cloudflow {
namespace {

using json = nlohmann::json;

constexpr const char* kApiVersion = "1.0.0";

int httpStatusForCode(const std::string& code) {
    if (code == "JOB_NOT_FOUND" || code == "NOT_FOUND") return 404;
    if (code == "DUPLICATE_JOB_ID" || code == "QUEUE_FULL" || code == "HEAP_EMPTY" ||
        code == "NO_AVAILABLE_WORKER" || code == "INVALID_STATE") {
        return 409;
    }
    if (code == "INTERNAL_ERROR") return 500;
    return 400;  // INVALID_* validation failures
}

void respondOk(httplib::Response& res, const json& data, int status = 200) {
    json body;
    body["success"] = true;
    body["data"] = data;
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

void respondError(httplib::Response& res, int status, const std::string& code,
                  const std::string& message) {
    json body;
    body["success"] = false;
    body["error"]["code"] = code;
    body["error"]["message"] = message;
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

void respondError(httplib::Response& res, const Result& result) {
    respondError(res, httpStatusForCode(result.code), result.code, result.message);
}

json jobJson(const HashTable& registry, const Job& job) {
    json j;
    j["jobID"] = job.jobID;
    j["userID"] = job.userID;
    j["description"] = job.description;
    j["priority"] = job.priority;
    j["executionTime"] = job.executionTime;
    j["remainingTime"] = job.remainingTime;
    j["submissionSequence"] = job.submissionSequence;
    j["status"] = toString(job.status);
    j["progress"] = job.progressPercent();
    j["isTerminal"] = isTerminal(job.status);
    j["hashBucket"] = static_cast<int>(registry.hashFunction(job.jobID));
    return j;
}

json jobListJson(const HashTable& registry, const std::vector<Job*>& jobs) {
    json list = json::array();
    for (const Job* job : jobs) {
        if (job != nullptr) list.push_back(jobJson(registry, *job));
    }
    return list;
}

json workerJson(const HashTable& registry, const Worker& worker) {
    json j;
    j["workerID"] = worker.id();
    j["available"] = worker.isAvailable();
    j["busy"] = worker.isBusy();
    const Job* job = worker.currentJob();
    if (job == nullptr) {
        j["job"] = nullptr;
    } else {
        json jobData = jobJson(registry, *job);
        jobData["workerID"] = worker.id();
        j["job"] = jobData;
    }
    return j;
}

json workersArray(const CloudFlowManager& manager) {
    json list = json::array();
    for (const auto& worker : manager.workers()) {
        list.push_back(workerJson(manager.registry(), worker));
    }
    return list;
}

bool readJsonBody(const httplib::Request& req, json& payload, std::string& error) {
    if (req.body.empty()) {
        error = "Request body must be a JSON object.";
        return false;
    }
    payload = json::parse(req.body, nullptr, false);  // never throws
    if (payload.is_discarded() || !payload.is_object()) {
        error = "Request body must be a valid JSON object.";
        return false;
    }
    return true;
}

bool readIntField(const json& payload, const char* key, int& value, std::string& error) {
    if (!payload.contains(key)) {
        error = std::string("Missing field '") + key + "'.";
        return false;
    }
    const json& node = payload.at(key);
    // Unsigned values must be checked first: is_number_integer() is also true
    // for number_unsigned, and get<int>() would silently narrow the value.
    if (node.is_number_unsigned()) {
        const auto raw = node.get<unsigned long long>();
        if (raw > 100000ULL) {
            error = std::string("Field '") + key + "' is out of range.";
            return false;
        }
        value = static_cast<int>(raw);
        return true;
    }
    if (node.is_number_integer()) {
        const auto raw = node.get<long long>();
        if (raw < -100000LL || raw > 100000LL) {
            error = std::string("Field '") + key + "' is out of range.";
            return false;
        }
        value = static_cast<int>(raw);
        return true;
    }
    if (node.is_number_float()) {
        const double raw = node.get<double>();
        if (raw < -100000.0 || raw > 100000.0 || raw != static_cast<double>(static_cast<int>(raw))) {
            error = std::string("Field '") + key + "' must be a whole number.";
            return false;
        }
        value = static_cast<int>(raw);
        return true;
    }
    if (node.is_string()) {
        const std::string text = node.get<std::string>();
        char* end = nullptr;
        const long parsed = std::strtol(text.c_str(), &end, 10);
        if (end == nullptr || *end != '\0' || text.empty()) {
            error = std::string("Field '") + key + "' must be a number.";
            return false;
        }
        if (parsed < -100000L || parsed > 100000L) {
            error = std::string("Field '") + key + "' is out of range.";
            return false;
        }
        value = static_cast<int>(parsed);
        return true;
    }
    error = std::string("Field '") + key + "' must be a number.";
    return false;
}

bool readStringField(const json& payload, const char* key, std::string& value, std::string& error) {
    if (!payload.contains(key)) {
        error = std::string("Missing field '") + key + "'.";
        return false;
    }
    const json& node = payload.at(key);
    if (node.is_string()) {
        value = node.get<std::string>();
        return true;
    }
    if (node.is_null()) {
        error = std::string("Field '") + key + "' must not be null.";
        return false;
    }
    if (node.is_number()) {
        value = node.dump();
        return true;
    }
    error = std::string("Field '") + key + "' must be a string.";
    return false;
}

// Position of a job inside the pipeline, `null` when not present in a structure.
json locationJson(const CloudFlowManager& manager, Job* job) {
    json location;
    location["queuePosition"] = nullptr;
    location["heapIndex"] = nullptr;
    location["historyPosition"] = nullptr;
    location["workerID"] = nullptr;
    if (job == nullptr) return location;

    const auto incoming = manager.incomingJobs();
    for (std::size_t i = 0; i < incoming.size(); ++i) {
        if (incoming[i] != nullptr && incoming[i]->jobID == job->jobID) {
            location["queuePosition"] = static_cast<int>(i) + 1;
        }
    }
    const int heapIndex = manager.heap().indexOf(job->jobID);
    if (heapIndex >= 0) location["heapIndex"] = heapIndex;
    const auto finished = manager.historyJobs();
    for (std::size_t i = 0; i < finished.size(); ++i) {
        if (finished[i] != nullptr && finished[i]->jobID == job->jobID) {
            location["historyPosition"] = static_cast<int>(i) + 1;
        }
    }
    const Worker* worker = manager.workerForJob(job->jobID);
    if (worker != nullptr) location["workerID"] = worker->id();
    return location;
}

json dashboardJson(const CloudFlowManager& manager) {
    const HashTable& registry = manager.registry();
    const std::vector<Job*> all = manager.allJobs();

    json data;
    json totals;
    totals["total"] = manager.totalJobs();
    totals["incoming"] = manager.queue().size();
    totals["waiting"] = manager.countByStatus(JobStatus::WAITING);
    totals["scheduled"] = manager.heap().size();
    totals["running"] = manager.countByStatus(JobStatus::RUNNING);
    totals["completed"] = manager.countByStatus(JobStatus::COMPLETED);
    totals["failed"] = manager.countByStatus(JobStatus::FAILED);
    data["totals"] = totals;

    json workerBlock;
    workerBlock["total"] = CloudFlowManager::kWorkerCount;
    workerBlock["available"] = manager.availableWorkerCount();
    workerBlock["busy"] = CloudFlowManager::kWorkerCount - manager.availableWorkerCount();
    workerBlock["list"] = workersArray(manager);
    data["workers"] = workerBlock;

    // Newest five jobs, newest first.
    json recent = json::array();
    const int recentLimit = 5;
    for (int i = static_cast<int>(all.size()) - 1; i >= 0 && recent.size() < recentLimit; --i) {
        if (all[static_cast<std::size_t>(i)] == nullptr) continue;
        recent.push_back(jobJson(registry, *all[static_cast<std::size_t>(i)]));
    }
    data["recentJobs"] = recent;

    json activity = json::array();
    for (const auto& worker : manager.workers()) {
        if (!worker.isBusy()) continue;
        json entry;
        entry["workerID"] = worker.id();
        entry["available"] = false;
        if (worker.currentJob() != nullptr) entry["job"] = jobJson(registry, *worker.currentJob());
        activity.push_back(entry);
    }
    data["activity"] = activity;

    json distribution = json::array();
    int highestCount = 0;
    for (int priority = CloudFlowManager::kMaxPriority; priority >= CloudFlowManager::kMinPriority; --priority) {
        int count = 0;
        for (const Job* job : all) {
            if (job != nullptr && job->priority == priority) ++count;
        }
        if (count > highestCount) highestCount = count;
        json entry;
        entry["priority"] = priority;
        entry["count"] = count;
        distribution.push_back(entry);
    }
    data["priorityDistribution"] = distribution;
    data["priorityDistributionMax"] = highestCount;

    json pipeline = json::array();
    pipeline.push_back({{"stage", "Incoming"}, {"status", "WAITING"}, {"count", manager.queue().size()}});
    pipeline.push_back({{"stage", "Scheduled"}, {"status", "SCHEDULED"}, {"count", manager.heap().size()}});
    pipeline.push_back({{"stage", "Running"}, {"status", "RUNNING"}, {"count", totals["running"]}});
    pipeline.push_back({{"stage", "Completed"}, {"status", "COMPLETED"}, {"count", totals["completed"]}});
    pipeline.push_back({{"stage", "Failed"}, {"status", "FAILED"}, {"count", totals["failed"]}});
    data["pipeline"] = pipeline;

    json registryStats;
    registryStats["buckets"] = registry.bucketCount();
    registryStats["jobs"] = registry.count();
    registryStats["collisions"] = registry.collisions();
    const double loadFactor = registry.bucketCount() > 0
                                  ? static_cast<double>(registry.count()) / registry.bucketCount()
                                  : 0.0;
    registryStats["loadFactor"] = loadFactor;
    data["registry"] = registryStats;

    data["queueCapacity"] = manager.queue().capacity();
    data["heapSize"] = manager.heap().size();
    data["historySize"] = manager.history().size();
    data["tick"] = manager.tickCount();
    data["workersAvailable"] = manager.availableWorkerCount();
    return data;
}

}  // namespace

class ApiServer::Impl {
public:
    Impl(CloudFlowManager& manager, std::string frontendDirectory)
        : manager_(manager),
          frontendDirectory_(std::move(frontendDirectory)),
          startedAt_(std::chrono::steady_clock::now()) {}

    void setup();
    bool mountFrontend();

    CloudFlowManager& manager_;
    std::string frontendDirectory_;
    std::chrono::steady_clock::time_point startedAt_;
    bool frontendMounted_ = false;
    std::mutex mutex_;
    httplib::Server server_;

private:
    void registerApiRoutes();
    void registerStaticRoutes();
};

namespace {

// Small helpers shared by the route lambdas.
void handleSubmit(CloudFlowManager& manager, const httplib::Request& req, httplib::Response& res) {
    json payload;
    std::string error;
    if (!readJsonBody(req, payload, error)) {
        respondError(res, 400, "INVALID_BODY", error);
        return;
    }

    std::string jobID;
    std::string userID;
    std::string description;
    int priority = 0;
    int executionTime = 0;

    if (!readStringField(payload, "jobID", jobID, error) ||
        !readStringField(payload, "userID", userID, error) ||
        !readStringField(payload, "description", description, error) ||
        !readIntField(payload, "priority", priority, error) ||
        !readIntField(payload, "executionTime", executionTime, error)) {
        respondError(res, 400, "INVALID_BODY", error);
        return;
    }

    Job* created = nullptr;
    const Result result =
        manager.submitJob(jobID, userID, description, priority, executionTime, &created);
    if (!result.ok) {
        respondError(res, result);
        return;
    }

    json data;
    data["job"] = jobJson(manager.registry(), *created);
    data["queuePosition"] = manager.queue().size();
    data["message"] = "Job '" + created->jobID + "' submitted to the incoming queue.";
    respondOk(res, data, 201);
}

void handleScheduleNext(CloudFlowManager& manager, httplib::Response& res) {
    Job* scheduled = nullptr;
    std::string workerID;
    const Result result = manager.scheduleNextJob(&scheduled, &workerID);
    if (!result.ok) {
        respondError(res, result);
        return;
    }
    json data;
    json jobData = jobJson(manager.registry(), *scheduled);
    jobData["workerID"] = workerID;
    data["job"] = jobData;
    data["workerID"] = workerID;
    data["message"] = "Job '" + scheduled->jobID + "' is now running on " + workerID + ".";
    respondOk(res, data);
}

}  // namespace

void ApiServer::Impl::registerApiRoutes() {
    httplib::Server& svr = server_;
    // Serialize access to the plain, non-thread-safe CloudFlowManager with a
    // mutex rather than shrinking cpp-httplib's thread pool to 1 (a single
    // thread blocks for the 5s HTTP keep-alive window on each connection).
    auto locked = [this](auto handler) {
        return [this, handler = std::move(handler)](const httplib::Request& req,
                                                    httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mutex_);
            handler(req, res);
        };
    };

    svr.Get("/api/health", locked([this](const httplib::Request&, httplib::Response& res) {
        const auto uptime = std::chrono::duration_cast<std::chrono::seconds>(
                                std::chrono::steady_clock::now() - startedAt_)
                                .count();
        json data;
        data["status"] = "ok";
        data["service"] = "CloudFlow";
        data["version"] = kApiVersion;
        data["uptimeSeconds"] = static_cast<long long>(uptime);
        data["jobs"] = manager_.totalJobs();
        data["workers"] = {{"total", CloudFlowManager::kWorkerCount},
                           {"available", manager_.availableWorkerCount()}};
        data["frontendMounted"] = frontendMounted_;
        respondOk(res, data);
    }));

    svr.Get("/api/dashboard", locked([this](const httplib::Request&, httplib::Response& res) {
        respondOk(res, dashboardJson(manager_));
    }));

    // List every registered job (hash table iteration) + bucket chains.
    svr.Get("/api/jobs", locked([this](const httplib::Request&, httplib::Response& res) {
        const HashTable& registry = manager_.registry();
        json bucketList = json::array();
        const auto rawBuckets = registry.buckets();
        for (std::size_t i = 0; i < rawBuckets.size(); ++i) {
            json entries = json::array();
            for (const std::string& id : rawBuckets[i]) {
                const Job* job = registry.search(id);
                if (job != nullptr) {
                    entries.push_back({{"jobID", job->jobID},
                                       {"priority", job->priority},
                                       {"status", toString(job->status)}});
                }
            }
            bucketList.push_back({{"index", static_cast<int>(i)}, {"jobs", entries}});
        }

        const double loadFactor = registry.bucketCount() > 0
                                      ? static_cast<double>(registry.count()) / registry.bucketCount()
                                      : 0.0;

        json data;
        data["jobs"] = jobListJson(registry, manager_.allJobs());
        data["total"] = manager_.totalJobs();
        data["buckets"] = bucketList;
        data["registry"] = {
            {"buckets", registry.bucketCount()},
            {"jobs", registry.count()},
            {"collisions", registry.collisions()},
            {"loadFactor", loadFactor}
        };
        respondOk(res, data);
    }));

    svr.Post("/api/jobs", locked([this](const httplib::Request& req, httplib::Response& res) {
        handleSubmit(manager_, req, res);
    }));

    svr.Post("/api/reset", locked([this](const httplib::Request&, httplib::Response& res) {
        manager_.reset();
        json data = dashboardJson(manager_);
        data["message"] = "Simulation reset. All data structures cleared.";
        respondOk(res, data);
    }));

    svr.Post("/api/demo", locked([this](const httplib::Request&, httplib::Response& res) {
        manager_.loadDemoScenario();
        json data = dashboardJson(manager_);
        data["message"] = "Demo scenario loaded across queue, max heap, workers, registry and history.";
        respondOk(res, data);
    }));

    // ---- incoming FIFO queue -------------------------------------------
    svr.Get("/api/queue", locked([this](const httplib::Request&, httplib::Response& res) {
        const auto jobs = manager_.incomingJobs();
        json list = json::array();
        int position = 0;
        for (const Job* job : jobs) {
            if (job == nullptr) continue;
            ++position;
            json entry = jobJson(manager_.registry(), *job);
            entry["position"] = position;
            list.push_back(entry);
        }
        json data;
        data["size"] = manager_.queue().size();
        data["capacity"] = manager_.queue().capacity();
        data["jobs"] = list;
        data["display"] = manager_.queue().display();
        respondOk(res, data);
    }));

    svr.Post("/api/queue/transfer", locked([this](const httplib::Request&, httplib::Response& res) {
        int transferred = 0;
        const Result result = manager_.transferIncomingToScheduler(&transferred);
        if (!result.ok) {
            respondError(res, result);
            return;
        }
        json data;
        data["transferred"] = transferred;
        data["queueSize"] = manager_.queue().size();
        data["heapSize"] = manager_.heap().size();
        data["message"] = transferred == 0
                              ? "The incoming queue was empty, nothing to transfer."
                              : std::to_string(transferred) + " job(s) moved into the priority scheduler.";
        respondOk(res, data);
    }));

    // ---- priority Max Heap ---------------------------------------------
    svr.Get("/api/scheduler", locked([this](const httplib::Request&, httplib::Response& res) {
        const auto heap = manager_.scheduledJobs();
        json nodes = json::array();
        for (std::size_t i = 0; i < heap.size(); ++i) {
            const Job* job = heap[i];
            if (job == nullptr) continue;
            json node = jobJson(manager_.registry(), *job);
            node["index"] = static_cast<int>(i);
            node["isMax"] = i == 0;
            nodes.push_back(node);
        }

        json order = json::array();
        int rank = 0;
        for (const Job* job : manager_.extractionOrder()) {
            if (job == nullptr) continue;
            ++rank;
            json entry;
            entry["rank"] = rank;
            entry["jobID"] = job->jobID;
            entry["priority"] = job->priority;
            entry["submissionSequence"] = job->submissionSequence;
            entry["description"] = job->description;
            order.push_back(entry);
        }

        json data;
        data["size"] = manager_.heap().size();
        data["heap"] = nodes;
        data["order"] = order;
        data["display"] = manager_.heap().display();
        const Job* top = manager_.heap().peek();
        data["max"] = top != nullptr ? jobJson(manager_.registry(), *top) : json(nullptr);
        data["availableWorkers"] = manager_.availableWorkerCount();
        respondOk(res, data);
    }));

    svr.Post("/api/scheduler/next", locked([this](const httplib::Request&, httplib::Response& res) {
        handleScheduleNext(manager_, res);
    }));

    // ---- workers / execution -------------------------------------------
    svr.Get("/api/workers", locked([this](const httplib::Request&, httplib::Response& res) {
        json data;
        data["workers"] = workersArray(manager_);
        data["total"] = CloudFlowManager::kWorkerCount;
        data["available"] = manager_.availableWorkerCount();
        data["busy"] = CloudFlowManager::kWorkerCount - manager_.availableWorkerCount();
        data["tick"] = manager_.tickCount();
        respondOk(res, data);
    }));

    svr.Post("/api/execution/tick", locked([this](const httplib::Request&, httplib::Response& res) {
        const TickOutcome outcome = manager_.advanceTick();
        json completed = json::array();
        for (const Job* job : outcome.completed) {
            if (job != nullptr) completed.push_back(jobJson(manager_.registry(), *job));
        }
        json running = json::array();
        for (const auto& entry : outcome.stillRunning) {
            if (entry.second == nullptr) continue;
            json item;
            item["workerID"] = entry.first;
            item["job"] = jobJson(manager_.registry(), *entry.second);
            running.push_back(item);
        }
        json data;
        data["tick"] = outcome.tick;
        data["completed"] = completed;
        data["completedCount"] = static_cast<int>(completed.size());
        data["running"] = running;
        data["workers"] = workersArray(manager_);
        data["availableWorkers"] = manager_.availableWorkerCount();
        data["historySize"] = manager_.history().size();
        data["message"] = completed.empty()
                              ? "Tick " + std::to_string(outcome.tick) + " processed, no job finished."
                              : std::to_string(completed.size()) + " job(s) completed on tick " +
                                    std::to_string(outcome.tick) + ".";
        respondOk(res, data);
    }));

    // ---- priority update ----------------------------------------------
    svr.Patch(R"(/api/jobs/([^/]+)/priority)",
              locked([this](const httplib::Request& req, httplib::Response& res) {
                  const std::string jobID = req.matches.size() > 1 ? req.matches[1].str() : "";
                  json payload;
                  std::string error;
                  if (!readJsonBody(req, payload, error)) {
                      respondError(res, 400, "INVALID_BODY", error);
                      return;
                  }
                  int priority = 0;
                  if (!readIntField(payload, "priority", priority, error)) {
                      respondError(res, 400, "INVALID_BODY", error);
                      return;
                  }
                  const Result result = manager_.updatePriority(jobID, priority);
                  if (!result.ok) {
                      respondError(res, result);
                      return;
                  }
                  const Job* job = manager_.findJob(jobID);
                  if (job == nullptr) {
                      respondError(res, 404, "JOB_NOT_FOUND", "Job '" + jobID + "' does not exist.");
                      return;
                  }
                  json data;
                  data["job"] = jobJson(manager_.registry(), *job);
                  data["location"] = locationJson(manager_, manager_.findJob(jobID));
                  data["message"] = "Priority of '" + jobID + "' updated to " +
                                    std::to_string(priority) + ".";
                  respondOk(res, data);
              }));

    // ---- job failure ---------------------------------------------------
    svr.Post(R"(/api/jobs/([^/]+)/fail)",
             locked([this](const httplib::Request& req, httplib::Response& res) {
                 const std::string jobID = req.matches.size() > 1 ? req.matches[1].str() : "";
                 Job* failed = nullptr;
                 const Result result = manager_.failJob(jobID, &failed);
                 if (!result.ok) {
                     respondError(res, result);
                     return;
                 }
                 json data;
                 data["job"] = jobJson(manager_.registry(), *failed);
                 data["historySize"] = manager_.history().size();
                 data["message"] = "Job '" + jobID + "' marked as FAILED and moved to history.";
                 respondOk(res, data);
             }));

    // ---- job registry search (hash table) ------------------------------
    svr.Get(R"(/api/jobs/([^/]+))", locked([this](const httplib::Request& req, httplib::Response& res) {
        const std::string jobID = req.matches.size() > 1 ? req.matches[1].str() : "";
        Job* job = manager_.findJob(jobID);
        if (job == nullptr) {
            respondError(res, 404, "JOB_NOT_FOUND", "Job '" + jobID + "' does not exist.");
            return;
        }
        const Worker* worker = manager_.workerForJob(jobID);
        json jobData = jobJson(manager_.registry(), *job);
        if (worker != nullptr) jobData["workerID"] = worker->id();
        json data;
        data["job"] = jobData;
        data["location"] = locationJson(manager_, job);
        data["hashBucket"] = static_cast<int>(manager_.registry().hashFunction(jobID));
        respondOk(res, data);
    }));

    // ---- history (linked list) -----------------------------------------
    svr.Get("/api/history", locked([this](const httplib::Request&, httplib::Response& res) {
        const auto jobs = manager_.historyJobs();
        json list = json::array();
        int position = 0;
        int completed = 0;
        int failed = 0;
        for (const Job* job : jobs) {
            if (job == nullptr) continue;
            ++position;
            json entry = jobJson(manager_.registry(), *job);
            entry["position"] = position;
            list.push_back(entry);
            if (job->status == JobStatus::COMPLETED) ++completed;
            if (job->status == JobStatus::FAILED) ++failed;
        }
        json data;
        data["size"] = manager_.history().size();
        data["completed"] = completed;
        data["failed"] = failed;
        data["jobs"] = list;
        data["display"] = manager_.history().display();
        data["tick"] = manager_.tickCount();
        respondOk(res, data);
    }));
}

void ApiServer::Impl::registerStaticRoutes() {
    httplib::Server& svr = server_;

    if (!frontendMounted_) {
        svr.Get("/", [this](const httplib::Request&, httplib::Response& res) {
            json data;
            data["message"] = "CloudFlow API is running, but the frontend directory was not found.";
            data["expectedDirectory"] = frontendDirectory_;
            data["hint"] = "Build with CMake so CLOUDFLOW_FRONTEND_DIR points at the frontend folder, "
                           "or run the binary from the project root.";
            data["health"] = "/api/health";
            respondOk(res, data);
        });
    }

    // Unmatched routes -> JSON 404 so API clients never receive HTML.
    svr.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
        if (res.status == 404) {
            if (req.path.rfind("/api/", 0) == 0) {
                respondError(res, 404, "NOT_FOUND", "Unknown API endpoint: " + req.path);
                return;
            }
        } else if (res.body.empty()) {
            respondError(res, res.status, res.status >= 500 ? "INTERNAL_ERROR" : "REQUEST_FAILED",
                         "Request failed with status " + std::to_string(res.status) + ".");
        }
    });
}

bool ApiServer::Impl::mountFrontend() {
    if (frontendDirectory_.empty()) return false;
    frontendMounted_ = server_.set_mount_point("/", frontendDirectory_);
    return frontendMounted_;
}

void ApiServer::Impl::setup() {
    server_.set_payload_max_length(1024 * 1024);

    // Allow concurrent HTTP keep-alive connections (browsers open up to 6 in
    // parallel) while serializing manager_ access with mutex_ inside API routes.
    server_.new_task_queue = [] { return new httplib::ThreadPool(16); };

    registerApiRoutes();
    registerStaticRoutes();

    // Only mutations and failures are logged to keep the console readable
    // while the dashboard polls the read-only endpoints.
    server_.set_logger([](const httplib::Request& req, const httplib::Response& res) {
        const bool mutation = req.method != "GET";
        const bool failure = res.status >= 400;
        if (!mutation && !failure) return;
        std::cout << "[http] " << req.method << " " << req.path << " -> " << res.status << "\n";
    });

    server_.set_exception_handler([](const httplib::Request& req, httplib::Response& res,
                                     std::exception_ptr ep) {
        std::string what = "unknown error";
        try {
            if (ep) std::rethrow_exception(ep);
        } catch (const std::exception& ex) {
            what = ex.what();
        } catch (...) {
            what = "unknown error";
        }
        std::cerr << "[error] " << req.method << " " << req.path << ": " << what << "\n";
        respondError(res, 500, "INTERNAL_ERROR", "The server could not process this request.");
    });
}

ApiServer::ApiServer(CloudFlowManager& manager, std::string frontendDirectory)
    : impl_(new Impl(manager, std::move(frontendDirectory))) {
    // Mount first, so registerStaticRoutes() knows whether it must provide a
    // fallback GET / handler for a missing frontend directory.
    impl_->mountFrontend();
    impl_->setup();
}

ApiServer::~ApiServer() = default;

bool ApiServer::listen(const std::string& host, int port) {
    if (!impl_) return false;
    if (!impl_->server_.bind_to_port(host, port)) {
        std::cerr << "[error] cannot bind " << host << ":" << port << "\n";
        return false;
    }
    return impl_->server_.listen_after_bind();
}

void ApiServer::stop() {
    if (impl_) impl_->server_.stop();
}

bool ApiServer::hasFrontendDirectory() const {
    return impl_ != nullptr && impl_->frontendMounted_;
}

}  // namespace cloudflow
