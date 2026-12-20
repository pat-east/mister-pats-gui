#pragma once

// /media/fat/mister-pat/api.txt: the API's switch and its token in one file (docs/API.md, "Security"), the pattern of kiosk.txt. The file exists = the
// API is on. Written atomically with mode 0600; the card is FAT, which keeps no modes, so on the device the file is readable by anyone who can read the card.
//
//   token=K7M29QXA
//   port=8080
//   control=0
//   manage=0
//   mcp=1

#include <string>

#include "Paths.h"

namespace api {

constexpr int kDefaultPort = 8080;
constexpr int kMinPort = 1024;
constexpr int kMaxPort = 65535;
constexpr const char *kConfigFile = MISTER_PAT_ROOT "/api.txt";

struct ApiConfig {
    std::string token;                 // normalised, eight characters
    int port = kDefaultPort;
    bool allowControl = false;         // "Allow control"
    bool allowManageGames = false;     // "Allow managing games"
    bool mcp = true;                   // serve /mcp as well

    bool operator==(const ApiConfig &o) const {
        return token == o.token && port == o.port && allowControl == o.allowControl && allowManageGames == o.allowManageGames && mcp == o.mcp;
    }
    bool operator!=(const ApiConfig &o) const { return !(*this == o); }
};

bool validPort(int port);
// false: the text has no valid token or the port is out of range (the file is broken, the API stays off). Unknown keys and comments are ignored.
bool parseConfig(const std::string &text, ApiConfig &out);
std::string formatConfig(const ApiConfig &config);
enum class LoadResult { Ok, Missing, Broken };
LoadResult loadConfig(const std::string &file, ApiConfig &out);
// Temporary file in the same directory (mode 0600 from the start, so the token is never readable by others), then rename.
bool saveConfig(const std::string &file, const ApiConfig &config);

}  // namespace api
