#include "api/HostCheck.h"

#include <cctype>

namespace api {
namespace {

bool ipv4(const std::string &h) {
    int parts = 0, digits = 0;
    for (char c : h) {
        if (c == '.') { if (digits == 0) return false; ++parts; digits = 0; }
        else if (c >= '0' && c <= '9') { if (++digits > 3) return false; }
        else return false;
    }
    return digits > 0 && parts == 3;
}

}  // namespace

bool hostAllowed(const std::string &hostHeader, const std::vector<std::string> &names) {
    if (hostHeader.empty()) return true;
    std::string host;
    if (hostHeader[0] == '[') {   // an IPv6 literal
        const size_t close = hostHeader.find(']');
        return close != std::string::npos;
    }
    const size_t colon = hostHeader.find(':');
    host = hostHeader.substr(0, colon);
    for (char &c : host) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (host.empty()) return false;
    if (ipv4(host)) return true;
    if (host == "mister.local" || host == "mister") return true;
    for (const std::string &name : names)
        if (host == name || host == name + ".local") return true;
    return false;
}

}  // namespace api
