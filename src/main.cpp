// CloudFlow - entry point
//
//   1. locate the frontend directory
//   2. start the C++ HTTP server (REST API + static files)
//   3. keep serving until the process is stopped

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "core/CloudFlowManager.h"
#include "server/ApiServer.h"

namespace {

constexpr int kDefaultPort = 8080;
constexpr const char* kDefaultHost = "127.0.0.1";

bool looksLikeFrontend(const std::filesystem::path& dir) {
    std::error_code ec;
    return std::filesystem::is_regular_file(dir / "index.html", ec);
}

std::string resolveFrontendDirectory(const std::string& explicitDir) {
    std::vector<std::filesystem::path> candidates;

    if (!explicitDir.empty()) candidates.emplace_back(explicitDir);
    if (const char* env = std::getenv("CLOUDFLOW_FRONTEND_DIR")) {
        if (env[0] != '\0') candidates.emplace_back(env);
    }
#ifdef CLOUDFLOW_FRONTEND_DIR
    candidates.emplace_back(CLOUDFLOW_FRONTEND_DIR);
#endif
    const std::vector<std::string> relativeDirs = {
        "frontend", "./frontend", "../frontend", "../../frontend", "CloudFlow/frontend", "../CloudFlow/frontend"};

    for (const auto& dir : relativeDirs) {
        std::error_code ec;
        const auto absolute = std::filesystem::absolute(dir, ec);
        candidates.push_back(ec ? std::filesystem::path(dir) : absolute);
    }

    for (const auto& candidate : candidates) {
        std::error_code ec;
        const auto absolute = std::filesystem::absolute(candidate, ec);
        const auto path = ec ? candidate : absolute;
        if (looksLikeFrontend(path)) return path.string();
    }
    return {};
}

void printUsage() {
    std::cout << "CloudFlow - simulated cloud job scheduler\n\n"
                 "Usage: cloudflow [--port <port>] [--host <host>] [--frontend <dir>] [--demo]\n\n"
                 "  --port      TCP port for the HTTP server (default 8080)\n"
                 "  --host      Interface to bind (default 127.0.0.1)\n"
                 "  --frontend  Directory that contains index.html\n"
                 "  --demo      Preload a multi-stage demo scenario on startup\n"
                 "  --help      Show this message\n";
}

}  // namespace

int main(int argc, char** argv) {
    int port = kDefaultPort;
    std::string host = kDefaultHost;
    std::string explicitFrontend;
    bool demoMode = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        }
        if (arg == "--demo") {
            demoMode = true;
            continue;
        }
        if (arg == "--port" && i + 1 < argc) {
            const int parsed = std::atoi(argv[++i]);
            if (parsed <= 0 || parsed > 65535) {
                std::cerr << "Invalid port: " << argv[i] << "\n";
                return 1;
            }
            port = parsed;
            continue;
        }
        if (arg == "--host" && i + 1 < argc) {
            host = argv[++i];
            continue;
        }
        if (arg == "--frontend" && i + 1 < argc) {
            explicitFrontend = argv[++i];
            continue;
        }
        std::cerr << "Unknown argument: " << arg << "\n";
        printUsage();
        return 1;
    }

    const std::string frontendDir = resolveFrontendDirectory(explicitFrontend);

    std::cout << "==============================================\n"
              << "  CloudFlow - simulated cloud job scheduler\n"
              << "  Data structures: FIFO queue, max heap,\n"
              << "                   hash table, linked list\n"
              << "  Workers: 3 simulated execution slots\n"
              << "==============================================\n";

    if (frontendDir.empty()) {
        std::cout << "[warn] frontend directory not found - only the REST API will be served\n"
                  << "       (pass --frontend <dir> or set CLOUDFLOW_FRONTEND_DIR)\n";
    } else {
        std::cout << "[info] serving frontend from: " << frontendDir << "\n";
    }

    cloudflow::CloudFlowManager manager;
    if (demoMode) {
        manager.loadDemoScenario();
        std::cout << "[info] demo scenario preloaded (" << manager.totalJobs() << " jobs across all stages)\n";
    }
    cloudflow::ApiServer server(manager, frontendDir);

    std::cout << "[info] listening on http://" << host << ":" << port << "\n"
              << "[info] API base: http://" << host << ":" << port << "/api\n"
              << "[info] press Ctrl+C to stop\n"
              << std::flush;

    if (!server.listen(host, port)) {
        std::cerr << "[error] could not start the server on " << host << ":" << port
                  << " (is the port already in use?)\n";
        return 1;
    }
    return 0;
}
