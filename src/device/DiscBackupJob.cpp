#include "DiscBackupJob.h"

#include "DebugLog.h"

DiscBackupJob::~DiscBackupJob() {
    cancel_ = true;
    if (thread_.joinable()) thread_.join();
}

bool DiscBackupJob::start(const std::string &device, const discbackup::Request &request) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_ || finished_) return false;
    if (thread_.joinable()) thread_.join();
    cancel_ = false;
    running_ = true;
    progress_ = discbackup::Progress();
    outcome_ = discbackup::Outcome();
    request_ = request;
    started_ = std::chrono::steady_clock::now();
    thread_ = std::thread(&DiscBackupJob::run, this, device, request);
    return true;
}

void DiscBackupJob::cancel() { cancel_ = true; }

void DiscBackupJob::reset() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (running_) return;
    }
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    finished_ = false;
    progress_ = discbackup::Progress();
    outcome_ = discbackup::Outcome();
}

DiscBackupJob::Status DiscBackupJob::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Status s;
    s.running = running_;
    s.finished = finished_;
    s.progress = progress_;
    s.outcome = outcome_;
    s.name = request_.name;
    s.system = request_.system;
    s.volumeName = request_.volume.name;
    if (running_ || finished_) {
        const auto end = running_ ? std::chrono::steady_clock::now() : ended_;
        s.elapsedSeconds = std::chrono::duration<double>(end - started_).count();
    }
    return s;
}

bool DiscBackupJob::active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_;
}

void DiscBackupJob::run(std::string device, discbackup::Request request) {
    DebugLog::info("disc backup: started; system=" + request.system + "; target=" + request.volume.name);
    discbackup::Outcome outcome;
    std::unique_ptr<discbackup::Drive> drive = discbackup::openDrive(device);
    if (!drive) {
        outcome.result = discbackup::Result::DriveError;
        outcome.detail = "The disc drive could not be opened.";
    } else {
        outcome = discbackup::backup(*drive, request, [this](const discbackup::Progress &p) {
            std::lock_guard<std::mutex> lock(mutex_);
            progress_ = p;
        }, cancel_);
    }
    static const char *const names[] = {"done", "cancelled", "exists", "no-space", "write-error", "read-error", "drive-error"};
    DebugLog::info(std::string("disc backup: ") + names[int(outcome.result)] + "; sectors=" + std::to_string(outcome.sectors) +
                   "; edc-checked=" + std::to_string(outcome.dataChecked) + "; gap-zeroed=" + std::to_string(outcome.gapZeroed) +
                   "; retried=" + std::to_string(outcome.retried));
    std::lock_guard<std::mutex> lock(mutex_);
    outcome_ = outcome;
    ended_ = std::chrono::steady_clock::now();
    running_ = false;
    finished_ = true;
}
