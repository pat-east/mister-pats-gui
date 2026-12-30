#include "HashJob.h"

#include <algorithm>
#include <chrono>
#include <set>
#include <sys/stat.h>
#include <utility>
#include <vector>

#include "DebugLog.h"
#include "Fingerprint.h"
#include "db/Database.h"

namespace {
constexpr size_t kBatch = 20;   // one commit
constexpr long long kSampled = 256 * 1024;
}

HashJob::~HashJob() {
    stop_ = true;
    wait();
}

void HashJob::wait() {
    if (thread_.joinable()) thread_.join();
}

void HashJob::update(bool quiet, float deltaSeconds, const std::string &databaseFile) {
    quiet_ = quiet;
    if (again_ > 0.0f) again_ -= deltaSeconds;
    if (!quiet || running_ || again_ > 0.0f) return;
    wait();
    again_ = kAgainSeconds;
    running_ = true;
    thread_ = std::thread([this, databaseFile] {
        run(databaseFile);
        running_ = false;
    });
}

void HashJob::run(const std::string &file) {
    db::Database *database = db::open(file);
    if (!database) return;
    std::set<std::pair<long long, std::string>> unreachable;   // not there now: asked again in a later run
    size_t taken = 0;
    while (!stop_) {
        std::vector<db::HashTask> tasks = db::hashTasks(*database, kBatch + unreachable.size());
        std::vector<std::pair<db::HashTask, std::string>> values;
        for (const db::HashTask &task : tasks) {
            while (!quiet_ && !stop_) std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if (stop_) break;
            if (unreachable.count({task.file, task.algorithm})) continue;
            struct stat st;
            if (stat(task.path.c_str(), &st) != 0) {
                unreachable.insert({task.file, task.algorithm});
                continue;
            }
            values.push_back({task, fingerprint::of(task.algorithm, task.path)});
            const long long size = static_cast<long long>(st.st_size);   // a file over the limit is not read for "crc32"
            const long long read = task.algorithm != "crc32" ? std::min(size, kSampled) : size > fingerprint::kWholeCrcLimit ? 0 : size;
            const long long pause = bytesPerSecond > 0 ? 1000 * read / bytesPerSecond : 0;
            for (long long waited = 0; waited < pause && !stop_; waited += 100)
                std::this_thread::sleep_for(std::chrono::milliseconds(std::min(100LL, pause - waited)));
        }
        if (values.empty() || !db::storeHashes(*database, values)) break;
        taken += values.size();
    }
    if (taken) {
        long hashed = 0, files = 0;
        db::hashProgress(*database, hashed, files);
        DebugLog::info("database: " + std::to_string(taken) + " fingerprints taken, " + std::to_string(hashed) + " of " + std::to_string(files) + " files have one");
    }
}
