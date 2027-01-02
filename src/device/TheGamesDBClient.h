#pragma once

#include <functional>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

class DiscArtworkService;
class GameScreenshotService;

class TheGamesDBClient {
public:
    enum class CheckState { NotChecked, Checking, Success, InvalidOrLimited, NetworkError, InvalidResponse };

    TheGamesDBClient();
    ~TheGamesDBClient();
    TheGamesDBClient(const TheGamesDBClient &) = delete;
    TheGamesDBClient &operator=(const TheGamesDBClient &) = delete;

    bool configured() const;
    // The saved API key (empty = none). For the box art run's fallback; never log it.
    std::string apiKey() const;
    // The user's reference of a game's file (docs/CURATION.md, U9): its id at TheGamesDB, "none" (not there) or empty. The host, which has the
    // database, says how.
    void setReferenceLookup(std::function<std::string(const std::string &path)> lookup) { lookup_ = std::move(lookup); }
    std::string reference(const std::string &path) const { return lookup_ ? lookup_(path) : std::string(); }
    bool startApiKeyCheck();
    bool checking() const;
    CheckState checkState() const;
    std::string checkStatus() const;
    static const char *settingsPath();
    // Writes the key into the settings file (`apikey="..."`, the other lines of the file stay as they are) atomically and with the
    // owner-only mode the file is created with. An empty key removes it. False: nothing was changed (the key has a space, a quote, a
    // backslash or a control character, is longer than 256 bytes, or the file could not be written). The key is never logged.
    bool saveKey(const std::string &key);

private:
    std::function<std::string(const std::string &)> lookup_;
    friend class DiscArtworkService;
    friend class GameScreenshotService;
    std::string readKey() const;
    void ensureSettingsFile() const;
    void workerLoop();

    mutable std::mutex mutex_;
    mutable std::mutex keyMutex_;
    mutable std::string cachedKey_;
    mutable std::chrono::steady_clock::time_point keyCacheCheckedAt_{};
    mutable bool keyCacheInitialized_ = false;
    std::condition_variable wake_;
    CheckState state_ = CheckState::NotChecked;
    std::string allowanceStatus_;
    std::string activeKey_;
    std::string checkedKey_;
    bool pending_ = false;
    bool stopping_ = false;
    std::atomic<bool> cancelCurrent_{false};
    std::thread worker_;
};
