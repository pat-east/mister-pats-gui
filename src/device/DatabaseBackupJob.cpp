#include "DatabaseBackupJob.h"

#include <ctime>

#include "DebugLog.h"
#include "db/Backup.h"

DatabaseBackupJob::~DatabaseBackupJob() {
    stop_ = true;
    wait();
}

void DatabaseBackupJob::start(const std::string &file, std::function<std::vector<std::string>()> copiesTo) {
    if (running_) return;
    wait();
    running_ = true;
    thread_ = std::thread([this, file, copiesTo] {
        db::dailyBackup(file, std::time(nullptr), &stop_);
        if (copiesTo) {
            const bool ok = db::mirrorBackups(file, copiesTo(), &stop_);
            if (!ok && !failed_) DebugLog::warn("database: a backup could not be copied to a USB drive");
            failed_ = !ok;
        }
        running_ = false;
    });
}

void DatabaseBackupJob::wait() {
    if (thread_.joinable()) thread_.join();
}
