// Host-side checks for src/device/ApiKeyFile.h: the apikey line of thegamesdb-settings.ini that the key entry writes.
// Build and run:  make -C tests

#include <cstdio>
#include <string>

#include "../src/device/ApiKeyFile.h"

namespace {
int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
}  // namespace

int main() {
    using apikeyfile::validKey;
    using apikeyfile::withKey;
    check(validKey("0123abcdEF-key_9") && validKey(""), "letters, digits, dash and underscore are a key; empty removes it");
    check(!validKey("ab cd") && !validKey("ab\"cd") && !validKey("ab\\cd") && !validKey("ab\ncd") && !validKey("ab\tcd"),
          "a space, a quote, a backslash and control characters are not");
    check(!validKey(std::string(257, 'a')) && validKey(std::string(256, 'a')), "256 bytes at most");

    check(withKey("apikey=\"\"\n", "KEY1") == "apikey=\"KEY1\"\n", "the initial file gets the key");
    check(withKey("", "KEY1") == "apikey=\"KEY1\"\n", "an empty file gets the line");
    check(withKey("apikey=\"OLD\"\n", "") == "apikey=\"\"\n", "an empty key writes an empty value (removes it)");
    check(withKey("# my key\n\napikey = \"OLD\"\nother=1\n", "NEW") == "# my key\n\napikey=\"NEW\"\nother=1\n",
          "comments, blank lines and other settings stay; spaces around = are accepted");
    check(withKey("other=1\n", "NEW") == "other=1\napikey=\"NEW\"\n", "a file without the line gets it at the end");
    check(withKey("apikey=\"A\"\napikey=\"B\"\n", "NEW") == "apikey=\"NEW\"\n", "a second apikey line is dropped");
    check(withKey("#apikey=\"A\"\n;apikey=\"B\"\n", "NEW") == "#apikey=\"A\"\n;apikey=\"B\"\napikey=\"NEW\"\n", "commented-out lines are not the key");
    check(withKey("apikey=\"OLD\"\r\nx=2\r\n", "NEW") == "apikey=\"NEW\"\nx=2\n", "Windows line endings are normalised");
    check(withKey("apikey=\"OLD\"", "NEW") == "apikey=\"NEW\"\n", "a last line without a newline");
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
