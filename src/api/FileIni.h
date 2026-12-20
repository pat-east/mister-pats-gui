#pragma once

// IniSource on files: the device's MiSTer.ini, or a scratch copy in a test. The device's own (makeIniSource) is built from the default paths in DeviceIni.cpp.

#include <functional>

#include "IniGuard.h"
#include "api/IniSource.h"

namespace api {

struct FileIniPaths {
    std::string ini, example, backupDir;
    IniGuard::Paths guard;
};

class FileIni : public IniSource {
public:
    FileIni(const FileIniPaths &paths, const IniGuard::Clock &clock, std::function<std::vector<std::string>()> cores);
    bool read(std::string &content, std::string &error) override;
    std::set<std::string> knownKeys() override;
    std::vector<std::string> coreNames() override { return cores_ ? cores_() : std::vector<std::string>(); }
    bool writeContent(const std::string &content, bool &changed, std::string &error) override;
    bool writeChanges(const std::vector<IniEdit::Change> &changes, bool &changed, std::string &error) override;
    IniPending pending() override;

private:
    // After a write: keep the old file for the undo, or put it back when that is not possible (no way back, no change).
    bool arm(const std::string &previous, bool &changed, std::string &error);
    FileIniPaths paths_;
    IniGuard guard_;
    std::function<std::vector<std::string>()> cores_;
};

}  // namespace api
