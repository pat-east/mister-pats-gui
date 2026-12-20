#include "api/FileIni.h"

#include <cctype>
#include <fstream>
#include <sstream>

#include "MisterIni.h"
#include "SafeFileWrite.h"

namespace api {
namespace {

std::string readAll(const std::string &path, bool &ok) {
    std::ifstream in(path, std::ios::binary);
    ok = bool(in);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

}  // namespace

FileIni::FileIni(const FileIniPaths &paths, const IniGuard::Clock &clock, std::function<std::vector<std::string>()> cores)
    : paths_(paths), guard_(paths.guard, clock), cores_(std::move(cores)) {}

bool FileIni::read(std::string &content, std::string &error) {
    bool ok = false;
    content = readAll(paths_.ini, ok);
    if (!ok) error = "MiSTer.ini could not be read.";
    return ok;
}

// Every "key=" and ";key=" line of the Main's own example file.
std::set<std::string> FileIni::knownKeys() {
    bool ok = false;
    const std::string text = readAll(paths_.example, ok);
    std::set<std::string> keys;
    if (!ok) return keys;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        size_t i = 0;
        while (i < line.size() && (line[i] == ';' || line[i] == '#' || line[i] == ' ' || line[i] == '\t')) ++i;
        const size_t start = i;
        while (i < line.size() && (std::islower((unsigned char)line[i]) || std::isdigit((unsigned char)line[i]) || line[i] == '_')) ++i;
        if (i > start && i < line.size() && line[i] == '=') keys.insert(line.substr(start, i - start));
    }
    return keys;
}

bool FileIni::arm(const std::string &previous, bool &changed, std::string &error) {
    bool ok = false;
    const std::string now = readAll(paths_.ini, ok);
    changed = ok && now != previous;
    if (!changed) return true;   // nothing changed on disk: nothing to check after a restart
    {   // A change that puts the file back as it was when the user last confirmed leaves nothing to confirm: no countdown for a change that is gone.
        bool haveCopy = false;
        const std::string kept = readAll(paths_.guard.before, haveCopy);
        if (haveCopy && kept == now) { guard_.keep(); return true; }
    }
    if (!guard_.arm(previous, error)) {
        SafeFileWrite::atomicWrite(paths_.ini, previous);   // without the copy there is no way back, so the write does not stand
        changed = false;
        return false;
    }
    return true;
}

bool FileIni::writeContent(const std::string &content, bool &changed, std::string &error) {
    changed = false;
    std::string previous;
    if (!MisterIni::writeContent(content, error, &previous, paths_.ini, paths_.backupDir)) return false;
    return arm(previous, changed, error);
}

bool FileIni::writeChanges(const std::vector<IniEdit::Change> &changes, bool &changed, std::string &error) {
    changed = false;
    std::string previous;
    if (!MisterIni::writeChanges(changes, error, &previous, paths_.ini, paths_.backupDir)) return false;
    return arm(previous, changed, error);
}

IniPending FileIni::pending() {
    IniPending p;
    const IniGuard::Status s = guard_.peek();   // a look only: the GUI starts the countdown, not a client that reads
    switch (s.state) {
        case IniGuard::State::None: break;
        case IniGuard::State::SavedNotRestarted: p.state = "savedNotRestarted"; break;
        case IniGuard::State::Confirming: p.state = "confirming"; p.secondsLeft = s.secondsLeft; break;
        case IniGuard::State::Expired: p.state = "expired"; break;
    }
    return p;
}

}  // namespace api
