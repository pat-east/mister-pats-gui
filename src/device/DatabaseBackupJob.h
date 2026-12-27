#pragma once

// The day's backup of the database on a thread of its own (db/Backup.h). The GUI starts it at a quiet moment; ending the GUI ends a
// copy that is still being made.

#include <atomic>
#include <string>
#include <thread>

class DatabaseBackupJob {
public:
    ~DatabaseBackupJob();
    void start(const std::string &file);   // nothing while one is running
    void wait();

private:
    std::thread thread_;
    std::atomic<bool> running_{false}, stop_{false};
};
