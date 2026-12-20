#pragma once

// DNS rebinding guard (docs/API.md, "Security"): a web page on another site can point its own name at the MiSTer's address. The Host header then
// carries that name. Only an IP address, `mister.local` and the MiSTer's own host name are accepted; anything else gets 421.

#include <string>
#include <vector>

namespace api {

// `hostHeader` as sent ("192.168.1.20:8080", "[fe80::1]:8080", "mister.local"); `names` the accepted host names, lower case, without ".local".
// An empty header is accepted (HTTP/1.0 clients send none and a browser always does).
bool hostAllowed(const std::string &hostHeader, const std::vector<std::string> &names);

}  // namespace api
