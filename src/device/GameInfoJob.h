#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "Downloader.h"
#include "GameDatabase.h"
#include "LaunchBoxMetadata.h"
#include "LibretroMetadata.h"
#include "RommImport.h"

class RommClient;

// Settings -> Game data -> Game info: fetches the game facts for the systems of the game list from the sources the user chose,
// driven from the frame loop like MediaScraper. Interrupting costs nothing: what was written stays.
//
//  - Libretro (LibretroMetadata): one field of one system per step(), a second or two for each.
//  - LaunchBox (LaunchBoxMetadata): the archive downloads on a worker thread (the bar follows the file's size), then one block of
//    the XML is read per step() (about 2,000 steps, 10 to 15 ms each on the MiSTer), then the files are written. The archive
//    on the card is deleted when the job ends, however it ends.
//  - RomM (RommImport): the user's own server, read on a worker thread platform by platform; one file per system (RommIndex).
// Libretro runs first, then LaunchBox, then RomM, so a stopped later run keeps the earlier facts.
class GameInfoJob {
public:
    enum class State { Idle, Working, Done, Failed };
    enum Source : unsigned { Libretro = 1, LaunchBox = 2, Romm = 4 };

    // What one source did.
    struct SourceResult {
        bool selected = false;
        bool ok = false;
        size_t systems = 0;   // systems that have a file from it now
        size_t games = 0;     // LaunchBox: games read for those systems
        size_t rated = 0;     // LaunchBox: of them with a rating
        std::string error;
    };

    GameInfoJob() = default;
    GameInfoJob(const GameInfoJob &) = delete;
    GameInfoJob &operator=(const GameInfoJob &) = delete;
    ~GameInfoJob();

    // The user's RomM server (Settings -> Game data -> RomM); without it, or while it is not set up, RomM cannot be chosen.
    void setRommClient(const RommClient *client) { romm_ = client; }

    // `systemKeys` empty means every system of the database that a chosen source has data for. `sources` is a mask of Source.
    void start(const GameDatabase &database, const std::vector<std::string> &systemKeys, unsigned sources = Libretro,
               const std::string &directory = LibretroMetadata::kDirectory,
               const std::string &launchBoxDirectory = LaunchBoxMetadata::kDirectory,
               const std::string &rommDirectory = RommIndex::kDirectory);
    void step();
    void cancel();

    State state() const { return state_; }
    bool running() const { return state_ == State::Working; }
    float progress() const;
    std::string statusLine() const;
    const std::string &error() const { return error_; }
    unsigned sources() const { return sources_; }

    size_t updated() const { return libretro_.systems; }   // systems whose libretro file was written
    size_t withoutData() const { return without_; }        // systems with no files from libretro (disc systems) or a failed download
    size_t total() const { return systems_.size(); }
    const SourceResult &libretro() const { return libretro_; }
    const SourceResult &launchBox() const { return launchBox_; }
    const SourceResult &romm() const { return rommResult_; }

    // Where the LaunchBox archive is kept while it is read.
    static constexpr const char *kArchive = MISTER_PAT_ROOT "/game-info-launchbox.zip.part";
    // Free space the LaunchBox run asks for: the archive plus room for the files.
    static constexpr uint64_t kNeededBytes = 200ull * 1000 * 1000;

private:
    enum class Phase { Libretro, Download, Read, Romm, Done };
    struct Entry { std::string key, name, platform; };

    void afterLibretro();
    void startDownload();
    void stepDownload();
    void stepRead();
    void end();
    void joinWorker();
    void dropArchive();
    void failLaunchBox(const std::string &why);
    void afterLaunchBox();
    void stepRomm();

    State state_ = State::Idle;
    Phase phase_ = Phase::Done;
    unsigned sources_ = 0;
    Downloader downloader_;
    std::string directory_, launchBoxDirectory_, rommDirectory_;
    std::vector<Entry> systems_;
    size_t position_ = 0;
    bool jobOpen_ = false;
    LibretroMetadata::Job job_;
    size_t without_ = 0;
    SourceResult libretro_, launchBox_, rommResult_;
    std::string error_;

    // LaunchBox
    std::map<std::string, std::vector<std::string>> wanted_;   // the database's platform -> system keys
    LaunchBoxMetadata::Import import_;
    std::thread worker_;
    std::atomic<bool> cancel_{false};
    std::atomic<uint64_t> bytes_{0};
    std::atomic<int> download_{0};   // 0 running, 1 arrived, 2 failed
    std::string downloadError_;      // written by the worker before download_ is set

    // RomM
    const RommClient *romm_ = nullptr;
    RommCredentials rommLogin_;
    std::vector<RommImport::System> rommSystems_;
    RommImport rommImport_;
};
