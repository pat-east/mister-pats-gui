// Host-side checks for src/device/KioskLock: the kiosk file is the switch, the PIN is four digits, a broken file does not lock anyone out.
// Build and run:  make -C tests

#include <cstdio>
#include <fstream>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

#include "KioskLock.h"

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string content(const std::string &file) {
    std::ifstream in(file);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

}  // namespace

int main() {
    const std::string file = "/tmp/kiosk_lock_test_" + std::to_string(getpid()) + ".txt";
    std::remove(file.c_str());
    check(KioskLock::validPin("1234") && KioskLock::validPin("0000"), "four digits are a PIN");
    check(!KioskLock::validPin("123") && !KioskLock::validPin("12345") && !KioskLock::validPin("12a4") && !KioskLock::validPin(""),
          "anything else is not");
    {
        KioskLock lock(file);
        check(!lock.enabled(), "without a file kiosk mode is off");
        check(!lock.check("1234"), "and no PIN is right");
        check(!lock.enable("12"), "a short PIN is refused");
        check(!lock.enabled() && access(file.c_str(), F_OK) != 0, "and nothing is written for it");
        check(lock.enable("4821"), "a PIN switches it on");
        check(lock.enabled() && access(file.c_str(), F_OK) == 0, "the file is there");
        check(content(file) == "pin=4821\n", "it holds the PIN in plain text");
        check(lock.check("4821") && !lock.check("4822") && !lock.check(""), "only the right PIN fits");
        struct stat info {};
        stat(file.c_str(), &info);
        check((info.st_mode & 0077) == 0, "the file is readable by its owner only");
        check(access((file + ".new").c_str(), F_OK) != 0, "no temporary file is left");
        check(lock.disable() && !lock.enabled() && access(file.c_str(), F_OK) != 0, "switching it off removes the file");
        check(lock.disable(), "switching it off again is fine");
    }
    {   // a file made by hand, a new object (a restart)
        { std::ofstream out(file); out << "pin=0007\n"; }
        KioskLock lock(file);
        check(lock.enabled() && lock.check("0007"), "a file made by hand is read, leading zeros included");
    }
    {   // a broken file must not lock the owner out of Settings
        { std::ofstream out(file); out << "pin=abc\n"; }
        KioskLock lock(file);
        check(!lock.enabled(), "a file without a valid PIN means off");
        { std::ofstream out(file); out << "# nothing here\n"; }
        KioskLock other(file);
        check(!other.enabled(), "an empty file as well");
    }
    {   // the file changes while the object lives (deleted over SSH): noticed within a few seconds
        { std::ofstream out(file); out << "pin=1111\n"; }
        KioskLock lock(file);
        check(lock.enabled(), "on");
        std::remove(file.c_str());
        check(lock.enabled(), "a deleted file is not looked for before two seconds have passed");
        sleep(3);
        check(!lock.enabled(), "but after them it is (the forgotten PIN is cured over SSH)");
    }
    std::remove(file.c_str());
    std::printf("\n%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
