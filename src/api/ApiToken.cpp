#include "api/ApiToken.h"

#include <cstring>

#include <fcntl.h>
#include <unistd.h>

namespace api {

std::string makeToken() {
    const int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return std::string();
    const size_t alphabet = std::strlen(kTokenAlphabet);
    const unsigned limit = 256u - 256u % unsigned(alphabet);   // bytes at or above it would favour the first characters
    std::string token;
    while (int(token.size()) < kTokenLength) {
        unsigned char byte;
        if (read(fd, &byte, 1) != 1) { close(fd); return std::string(); }
        if (byte < limit) token += kTokenAlphabet[byte % alphabet];
    }
    close(fd);
    return token;
}

std::string normalizeToken(const std::string &text) {
    std::string out;
    for (char c : text) {
        if (c == ' ' || c == '-') continue;
        out += (c >= 'a' && c <= 'z') ? char(c - 32) : c;
    }
    return out;
}

bool validToken(const std::string &text) {
    const std::string token = normalizeToken(text);
    if (int(token.size()) != kTokenLength) return false;
    for (char c : token)
        if (!std::strchr(kTokenAlphabet, c) || c == '\0') return false;
    return true;
}

bool tokenMatches(const std::string &stored, const std::string &given) {
    const std::string expected = normalizeToken(stored), actual = normalizeToken(given);
    if (expected.empty()) return false;
    // Every byte of the longer string is looked at, whatever the first difference is.
    unsigned diff = unsigned(expected.size() ^ actual.size());
    const size_t n = expected.size();
    for (size_t i = 0; i < n; ++i) diff |= unsigned(static_cast<unsigned char>(expected[i]) ^ static_cast<unsigned char>(i < actual.size() ? actual[i] : 0));
    return diff == 0;
}

std::string groupedToken(const std::string &token) {
    const std::string t = normalizeToken(token);
    if (int(t.size()) != kTokenLength) return t;
    return t.substr(0, 4) + " " + t.substr(4);
}

}  // namespace api
