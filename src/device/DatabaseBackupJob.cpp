#include "DatabaseBackupJob.h"

#include <ctime>

#include "db/Backup.h"

DatabaseBackupJob::~DatabaseBackupJob() {
    stop_ = true;
    wait();
}

void DatabaseBackupJob::start(const std::string &file) {
    if (running_) return;
    wait();
    running_ = true;
    thread_ = std::thread([this, file] {
        db::dailyBackup(file, std::time(nullptr), &stop_);
        running_ = false;
    });
}

void DatabaseBackupJob::wait() {
    if (thread_.joinable()) thread_.join();
}
