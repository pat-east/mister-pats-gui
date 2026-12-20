#pragma once

// MiSTer.ini for the API (docs/API.md, "MiSTer.ini and the MiSTer settings"): read it, write it whole or by setting, and say whether a change waits for the user's
// keep-or-undo after the next restart. Behind an interface so the tests answer without a MiSTer. The real one (FileIni) uses the same writer and the same guard as
// Settings → System → MiSTer (device/MisterIni, device/IniGuard), so an API change has the same backup and the same 30 seconds.

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "IniEdit.h"

namespace api {

struct IniPending {
    std::string state = "none";   // none, savedNotRestarted, confirming, expired
    int secondsLeft = 0;          // confirming
};

class IniSource {
public:
    virtual ~IniSource() = default;
    // The file as it is. False with `error` when it cannot be read.
    virtual bool read(std::string &content, std::string &error) = 0;
    // The keys the installed Main knows (its MiSTer_example.ini); empty when that file is not there.
    virtual std::set<std::string> knownKeys() = 0;
    // The installed cores (the rbf names without the date): the sections a user can give their own settings.
    virtual std::vector<std::string> coreNames() = 0;
    // Replaces the file / applies settings. Backup first, checked afterwards, then the 30-second check is armed for the next restart. False with a sentence in
    // `error` and the file as it was. `changed` says whether the file now differs from before.
    virtual bool writeContent(const std::string &content, bool &changed, std::string &error) = 0;
    virtual bool writeChanges(const std::vector<IniEdit::Change> &changes, bool &changed, std::string &error) = 0;
    virtual IniPending pending() = 0;
};

// The device's (DeviceIni.cpp).
std::shared_ptr<IniSource> makeIniSource();

}  // namespace api
