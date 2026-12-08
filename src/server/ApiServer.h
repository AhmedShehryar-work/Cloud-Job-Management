// CloudFlow - REST API + static frontend server (cpp-httplib)

#pragma once

#include <memory>
#include <string>

#include "core/CloudFlowManager.h"

namespace cloudflow {

// Wraps cpp-httplib and exposes the CloudFlow REST API. Every endpoint reads
// and mutates the real data structures through CloudFlowManager; no scheduling
// logic lives in the frontend.
class ApiServer {
public:
    ApiServer(CloudFlowManager& manager, std::string frontendDirectory);
    ~ApiServer();

    ApiServer(const ApiServer&) = delete;
    ApiServer& operator=(const ApiServer&) = delete;

    // Blocks until the server stops. Returns false when the port is unusable.
    bool listen(const std::string& host, int port);
    void stop();

    bool hasFrontendDirectory() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace cloudflow
