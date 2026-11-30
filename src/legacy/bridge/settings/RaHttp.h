#pragma once

// One HTTPS request through curl, for the RetroAchievements adapter (AppRetroAchievementsSettings). Neither libcurl nor a TLS library
// is linked (see Downloader.h); curl is started with posix_spawn and gets its whole request, the form values included, on standard
// input (`-K -`), so a password never appears in an argument list, a log or `ps`. https only, redirects only to https, a certificate
// bundle is required (no unchecked connection), the answer is bounded, and the call can be cancelled.

#include <atomic>
#include <string>
#include <utility>
#include <vector>

struct RaHttpResult {
    int status = 0;          // the HTTP status; 0 = no answer (no connection, timeout, cancelled, curl could not start)
    std::string body;        // the answer, at most maxBytes
    std::string error;       // status 0: a short technical reason ("curl exit 6", "no certificate bundle")
    bool cancelled = false;
};

namespace RaHttp {

using Fields = std::vector<std::pair<std::string, std::string>>;

// A GET (no fields) or a POST (form fields, url-encoded by curl). `headers` are full header lines ("Accept: application/json").
RaHttpResult request(const std::string &url, const Fields &fields, const std::vector<std::string> &headers,
                     size_t maxBytes, int timeoutSeconds, const std::atomic<bool> &cancel);

// A value inside a curl configuration line: quotes and backslashes escaped; false when it holds a line break (it would end the
// line and could start another option).
bool escapeForConfig(const std::string &value, std::string &out);

}  // namespace RaHttp
