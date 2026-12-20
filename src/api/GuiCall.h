#pragma once

// A question from the API service to the menu GUI that only the GUI can answer (it owns the RetroAchievements lookup, the settings, the jobs).
// Like the launch hand-over (LaunchInbox.h) it is plain files in the state directory, written to a temporary name and renamed:
//   gui-call-<id>   line 1: the operation, line 2: the time (seconds since 1970), the rest: the arguments as one line of JSON
//   gui-reply-<id>  line 1: the HTTP status, the rest: the answer body (JSON)
// The service waits a few seconds for the reply and withdraws the call when none comes. A call is taken (removed) by the GUI, so it is answered once.

#include <memory>
#include <string>
#include <vector>

namespace api {

struct GuiCallRequest {
    std::string id;
    std::string op;
    std::string args;   // JSON, one line
    long time = 0;
};

bool postGuiCall(const std::string &dir, const GuiCallRequest &request);
// Every call waiting (oldest first), removed from the directory; calls older than maxAgeSeconds are dropped.
std::vector<GuiCallRequest> takeGuiCalls(const std::string &dir, long maxAgeSeconds = 30);
bool hasGuiCalls(const std::string &dir);
void writeGuiReply(const std::string &dir, const std::string &id, int status, const std::string &body);
// False until the reply is there; removes it when it is.
bool takeGuiReply(const std::string &dir, const std::string &id, int &status, std::string &body);
void withdrawGuiCall(const std::string &dir, const std::string &id);

// What the service calls. Behind an interface so the tests answer without a GUI.
class GuiLink {
public:
    virtual ~GuiLink() = default;
    // True with the GUI's answer; false when none came within timeoutMs.
    virtual bool call(const std::string &op, const std::string &argsJson, int timeoutMs, int &status, std::string &body) = 0;
};

std::shared_ptr<GuiLink> makeGuiLink(const std::string &dir);

}  // namespace api
