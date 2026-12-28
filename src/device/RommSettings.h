#pragma once

#include <string>

// The login of the user's own RomM server (https://github.com/rommapp/romm), one small text file next to the other settings:
//
//   ROMM_URL="http://192.168.1.20:8080"   the server's address (plain http:// only for a home-network address)
//   ROMM_TOKEN="rmm_..."                  a Client API Token (RomM 4 and later: Administration -> Client API Tokens)
//   ROMM_USER="..."                       or a user name and password (HTTP Basic), used when no token is set
//   ROMM_PASSWORD="..."
//
// The file is not part of the settings backup, and its secrets are never logged or shown (they are masked). Its permissions do
// not protect it on the FAT/exFAT card: anyone with SSH or FTP access to the MiSTer can read it, so a read-only token is advised.
struct RommCredentials {
    std::string url, token, user, password;
    bool hasLogin() const { return !token.empty() || (!user.empty() && !password.empty()); }
    bool configured() const { return !url.empty() && hasLogin(); }
};

namespace RommSettings {

std::string defaultPath();

// Reads the file; missing keys and a missing file give empty values.
RommCredentials load(const std::string &path = defaultPath());

// Sets one of the four keys, keeping every other line as it is, and writes the file atomically (created with all four keys when
// it does not exist). False for an unknown key, a value with a line break, or a write that failed.
bool save(const std::string &key, const std::string &value, const std::string &path = defaultPath());

// Exposed for tests: one `KEY="value"` line, with the escapes undone.
bool parseLine(const std::string &line, std::string &key, std::string &value);

// The address the user typed, made the one form the client uses: "scheme://host[:port][/base]" without a slash at the end. No
// scheme means http:// for a home-network host and https:// otherwise. http:// is refused for a host that is not on the home
// network (a password or token would cross the Internet unencrypted). False with a reason in plain words when it is not usable.
// An empty text is valid (it removes the server) and gives an empty result.
bool normalizeUrl(const std::string &text, std::string &out, std::string &error);

// A host of the home network: localhost, 10/8, 172.16/12, 192.168/16, 127/8, 169.254/16, 100.64/10 (Tailscale and other
// carrier-grade NAT), a name without a dot, or one ending in .local, .lan, .home, .home.arpa or .internal.
bool privateHost(const std::string &host);

}  // namespace RommSettings
