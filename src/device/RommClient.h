#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>

#include "RommSettings.h"

// The user's own RomM server (https://github.com/rommapp/romm): its login (RommSettings), the connection test of Settings -> Game
// data -> RomM, and the one request function every RomM call goes through.
//
// Requests run curl like Downloader::fetchWithStatus does, with everything secret handed over on curl's standard input (never in
// its arguments, where `ps` would show it): `Authorization: Bearer <token>` when a token is set, else HTTP Basic with the user name
// and password. https:// is checked against the device's certificate bundle (no bundle, no request: a login is never sent over an
// unchecked connection); http:// is only possible for a home-network address (RommSettings::normalizeUrl). Redirects are not
// followed, so the login never goes anywhere but the server the user named.
class RommClient {
public:
    enum class CheckState { NotChecked, Checking, Ok, Rejected, Unreachable, NotRomm };

    RommClient();
    ~RommClient();
    RommClient(const RommClient &) = delete;
    RommClient &operator=(const RommClient &) = delete;

    // The login as it is in the file (read again after save()).
    RommCredentials credentials() const;
    bool configured() const { return credentials().configured(); }

    // Saves one value: "url", "token", "user" or "password". The address is normalised first (RommSettings::normalizeUrl); `error`
    // says in plain words why a value was not taken. The last check is forgotten.
    bool save(const std::string &field, const std::string &value, std::string &error);

    // The connection test on a worker: the server's version (GET /api/heartbeat), then the login (GET /api/users/me, or
    // GET /api/platforms for a token without the me.read scope). False when nothing can be checked (not configured) or a check runs.
    bool startCheck();
    CheckState checkState() const;
    // The row's value: "Not configured", "Configured", "Checking…", "RomM 5.5.2 · alice", or why it failed.
    std::string checkStatus() const;

    // One GET of `pathAndQuery` ("/api/roms?platform_ids=3") on the server, the body into `destination`. `httpStatus` is the server's
    // answer (0: none). False when no answer came or the body is empty; `error` says why.
    static bool get(const RommCredentials &login, const std::string &pathAndQuery, const std::string &destination, int &httpStatus,
                    size_t maxBytes, int timeoutSeconds, const std::atomic<bool> *cancel, std::string *error = nullptr);

    // Where a cover of RommIndex::Entry::cover is downloaded from: a path on the server becomes a URL on it (sendLogin true), a
    // provider's https:// address stays as it is (sendLogin false: the login is never sent to another host). Empty: not usable.
    static std::string coverUrl(const RommCredentials &login, const std::string &cover, bool &sendLogin);

    // Downloads that cover into `destination` (at most 8 MB). `httpStatus` as get() reports it; for a provider's copy 200 or 0.
    static bool fetchCover(const RommCredentials &login, const std::string &cover, const std::string &destination, int &httpStatus,
                           std::string *error = nullptr);

    // A request URL: the server's address and the path, with any character a URL cannot hold percent-encoded. Exposed for tests.
    static std::string urlFor(const std::string &server, const std::string &pathAndQuery);

private:
    void workerLoop();

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    RommCredentials login_;
    CheckState state_ = CheckState::NotChecked;
    std::string detail_;          // a successful check: "RomM 5.5.2 · alice"
    unsigned generation_ = 0;     // counts saves: a check of an older login is dropped
    bool pending_ = false, stopping_ = false;
    std::atomic<bool> cancel_{false};
    std::thread worker_;
};
