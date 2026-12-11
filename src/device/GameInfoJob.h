#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Downloader.h"
#include "GameDatabase.h"
#include "LibretroMetadata.h"

// Settings -> Game data -> Game info: fetches the game facts (LibretroMetadata) for the systems of the game list, one field of
// one system per step(), driven from the frame loop like MediaScraper. Interrupting costs nothing: what was written stays.
class GameInfoJob {
public:
    enum class State { Idle, Working, Done, Failed };

    // `systemKeys` empty means every system of the database that libretro has a platform for.
    void start(const GameDatabase &database, const std::vector<std::string> &systemKeys,
               const std::string &directory = LibretroMetadata::kDirectory);
    void step();
    void cancel();

    State state() const { return state_; }
    bool running() const { return state_ == State::Working; }
    float progress() const;
    std::string statusLine() const;
    const std::string &error() const { return error_; }

    size_t updated() const { return updated_; }       // systems whose file was written
    size_t withoutData() const { return without_; }   // systems with no files from libretro (disc systems) or a failed download
    size_t total() const { return systems_.size(); }

private:
    struct Entry { std::string key, name, platform; };

    State state_ = State::Idle;
    Downloader downloader_;
    std::string directory_;
    std::vector<Entry> systems_;
    size_t position_ = 0;
    bool jobOpen_ = false;
    LibretroMetadata::Job job_;
    size_t updated_ = 0, without_ = 0;
    std::string error_;
};
