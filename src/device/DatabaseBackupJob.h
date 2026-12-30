#pragma once

// The day's backup of the database on a thread of its own (db/Backup.h). The GUI starts it at a quiet moment; ending the GUI ends a
// copy that is still being made. The newest copy also goes into the folders
// `copiesTo` names (the USB drives); it is asked on the job's thread, as looking at a drive may take a moment.

#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

class DatabaseBackupJob {
public:
    ~DatabaseBackupJob();
    // Nothing while one is running.
    void start(const std::string &file, std::function<std::vector<std::string>()> copiesTo = nullptr);
    void wait();

private:
    std::thread thread_;
    std::atomic<bool> running_{false}, stop_{false};
    bool failed_ = false;   // a drive did not take its copy: said once
};
