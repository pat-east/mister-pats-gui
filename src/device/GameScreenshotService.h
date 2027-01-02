#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "TheGamesDBClient.h"

// Looks up screenshots only for the game whose options panel was opened.
// Network and cache work stay on one worker, never in the input or render path.
// The name of a game's folder under game-screenshots/ (the system's database key, or its name, and the game's title).
std::string gameScreenshotKey(const std::string &system, const std::string &title);

class GameScreenshotService {
public:
    enum class State { Idle, Searching, Ready, Missing };
    struct Snapshot {
        State state = State::Idle;
        std::string key;
        std::vector<std::string> screenshots;
    };

    explicit GameScreenshotService(TheGamesDBClient &client);
    ~GameScreenshotService();
    GameScreenshotService(const GameScreenshotService &) = delete;
    GameScreenshotService &operator=(const GameScreenshotService &) = delete;

    // `path`: the game's file, by which the user's reference is looked up (TheGamesDBClient::reference).
    void request(const std::string &systemKey, const std::string &title,
                 const std::vector<std::string> &localCandidates, const std::string &path = std::string());
    Snapshot snapshot() const;
    // Forgets what the last lookup found, so the next request() reads the card again.
    void forget();
    // Makes the pictures in `files` the screenshots of a game (`key` as gameScreenshotKey), in place of the ones stored. False, with nothing
    // removed, when the first cannot be saved.
    static bool store(const std::string &key, const std::vector<std::string> &files);

private:
    std::string ref_;   // of the last request
    struct Request {
        std::string key, systemKey, title;
        std::vector<std::string> localCandidates;
        std::string ref;   // the user's: a TheGamesDB id, "none" or empty
    };
    void workerLoop();
    Snapshot fetch(const Request &request);

    TheGamesDBClient &client_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
    Request pending_;
    Snapshot snapshot_;
    std::map<std::string, std::string> platformIds_;
    std::atomic<bool> cancel_{false};
    bool hasPending_ = false;
    bool stopping_ = false;
    std::chrono::steady_clock::time_point retryAt_{};
};
