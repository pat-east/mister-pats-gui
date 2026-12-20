#include "api/PlayControl.h"

#include <chrono>
#include <thread>

#include <fcntl.h>
#include <unistd.h>

namespace api {

DevicePlay::DevicePlay(std::string inboxDir, std::string commandPipe, int waitMilliseconds)
    : inbox_(std::move(inboxDir)), pipe_(std::move(commandPipe)), wait_(waitMilliseconds) {}

bool DevicePlay::returnToMenu(std::string &error) {
    const int fd = open(pipe_.c_str(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { error = "Main's command pipe cannot be opened. Is the MiSTer program running?"; return false; }
    const std::string command = std::string("load_core ") + kMenuCore + "\n";
    const ssize_t n = write(fd, command.data(), command.size());
    close(fd);
    if (n != ssize_t(command.size())) { error = "The command could not be written."; return false; }
    return true;
}

PlayOutcome DevicePlay::launch(const LaunchRequest &request, bool guiShowing, bool gameRunning) {
    PlayOutcome outcome;
    if (!writeLaunchRequest(inbox_, request)) { outcome.error = "The request could not be written."; return outcome; }
    if (!guiShowing) {
        // The GUI comes back when the menu core is loaded (about 15 seconds) and takes the request then; it is kept for two minutes.
        if (gameRunning && !returnToMenu(outcome.error)) { clearLaunchFiles(inbox_); return outcome; }
        outcome.kind = PlayOutcome::Queued;
        return outcome;
    }
    for (int waited = 0; waited <= wait_; waited += 50) {
        LaunchResult result;
        if (readLaunchResult(inbox_, request.id, result)) {
            outcome.kind = result.kind == LaunchResult::Started ? PlayOutcome::Started : result.kind == LaunchResult::NeedsVersion ? PlayOutcome::NeedsVersion : PlayOutcome::Failed;
            outcome.error = result.error;
            return outcome;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    clearLaunchFiles(inbox_);   // the GUI did not look in time: the request must not start a game later
    outcome.kind = PlayOutcome::GuiBusy;
    return outcome;
}

}  // namespace api
