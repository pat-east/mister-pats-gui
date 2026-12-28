#include "KioskLock.h"

#include "KeptFile.h"

#include <cstdio>
#include <fstream>
#include <sstream>

#include <sys/stat.h>
#include <unistd.h>

namespace {

bool allDigits(const std::string &text) {
    if (text.empty()) return false;
    for (char c : text)
        if (c < '0' || c > '9') return false;
    return true;
}

}  // namespace

bool KioskLock::validPin(const std::string &pin) { return int(pin.size()) == kPinLength && allDigits(pin); }

void KioskLock::reload(bool force) {
    const auto now = std::chrono::steady_clock::now();
    if (!force && read_ && now - readAt_ < std::chrono::seconds(2)) return;
    read_ = true;
    readAt_ = now;
    pin_.clear();
    std::stringstream in;
    std::string kept, line;
    bool exists = false;
    if (keptfile::read(file_, exists, kept)) in << kept;
    else {
        std::ifstream file(file_);
        if (file) in << file.rdbuf();
    }
    while (std::getline(in, line)) {
        if (line.compare(0, 4, "pin=") != 0) continue;
        std::string value = line.substr(4);
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
        if (validPin(value)) pin_ = value;   // anything else: not a PIN, kiosk mode stays off (a broken file must not lock the owner out)
        break;
    }
}

bool KioskLock::enabled() {
    reload(false);
    return !pin_.empty();
}

bool KioskLock::check(const std::string &pin) {
    reload(false);
    return !pin_.empty() && pin == pin_;
}

bool KioskLock::enable(const std::string &pin) {
    if (!validPin(pin)) return false;
    if (keptfile::write(file_, "pin=" + pin + "\n")) {
        reload(true);
        return pin_ == pin;
    }
    const std::string temporary = file_ + ".new";
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!out) return false;
        out << "pin=" << pin << "\n";
        out.flush();
        if (!out) { std::remove(temporary.c_str()); return false; }
    }
    chmod(temporary.c_str(), 0600);
    if (std::rename(temporary.c_str(), file_.c_str()) != 0) { std::remove(temporary.c_str()); return false; }
    reload(true);
    return pin_ == pin;
}

bool KioskLock::disable() {
    keptfile::remove(file_);
    if (std::remove(file_.c_str()) != 0 && access(file_.c_str(), F_OK) == 0) return false;   // gone already is fine
    reload(true);
    return pin_.empty();
}
