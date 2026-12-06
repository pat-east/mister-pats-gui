#pragma once

// Kiosk mode (docs/KIOSK.md): Settings ask for a 4-digit PIN. The PIN lives in a plain file on the card (`kiosk.txt`: `pin=1234`); the file
// is the switch: it exists = kiosk mode is on. A child lock, not security: delete the file over SSH when the PIN is forgotten.

#include <chrono>
#include <string>

#include "Paths.h"

class KioskLock {
public:
    static constexpr const char *kDefaultFile = MISTER_PAT_ROOT "/kiosk.txt";
    static constexpr int kPinLength = 4;

    explicit KioskLock(const std::string &file = kDefaultFile) : file_(file) {}

    // On or off. The file is read again at most every two seconds (this is asked every frame while Settings is open; the card is not read
    // each time), so a file deleted or created over SSH is noticed shortly after.
    bool enabled();
    bool check(const std::string &pin);
    // Switches it on with this PIN (exactly four digits): written to a temporary file and renamed, readable by root only.
    bool enable(const std::string &pin);
    bool disable();

    static bool validPin(const std::string &pin);

private:
    void reload(bool force);

    std::string file_;
    std::string pin_;                 // empty: off (no file, or a file that does not hold a valid PIN)
    bool read_ = false;
    std::chrono::steady_clock::time_point readAt_;
};
