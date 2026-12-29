#pragma once

#include <functional>
#include <string>
#include <vector>

struct Game;
struct GameSystem;

// Starts cores and games by handing an MGL to the running MiSTer binary through its command
// FIFO. Delegating keeps core loading, ROM mounting and the in-game OSD in proven code.
class Launcher {
public:
    // Builds and prints the MGL but keeps it to itself. Which menu slot a core expects can
    // only be read off its Verilog source, so being able to check the result without seizing
    // the television is what makes that mapping testable at all.
    void setDryRun(bool dryRun) { dryRun_ = dryRun; }

    // 0.9.1: lets the host choose another core than the system's own for the same system (the RetroAchievements core, see
    // bridge/settings/AppRetroAchievementsSettings). It gets the core path as the system names it ("_Console/SNES") and returns the path to
    // put in the MGL; returning the same path changes nothing. Empty = no resolver.
    void setCoreResolver(std::function<std::string(const std::string &)> resolver) { resolveCore_ = std::move(resolver); }

    bool launchGame(const GameSystem &system, const Game &game);
    bool launchCore(const GameSystem &system);
    bool launchPhysicalDisc(const std::string &mglPath);

    // An arcade .mra is self-describing — MiSTer's own loader branches on the extension and
    // parses it directly (see support/arcade/mra_loader.cpp), unlike every other system here,
    // which needs an .mgl naming a core plus a ROM. No .mgl is written for this path at all.
    bool launchArcade(const std::string &mraPath, const std::string &name);

    // A game that is an MGL of its own (the PC (486) packs: "_DOS Games/Blockout.mgl", see SystemCatalog::takesMglGames). MiSTer loads it
    // as it is, with the pack's slots and reset; nothing is written.
    static bool isMglGame(const std::string &path);
    bool launchMgl(const std::string &mglPath, const std::string &name);

    // For the attract mode (docs: _vnext/ATTRACT-MODE.md): everything launchGame() does except writing the MGL file and sending the command.
    // `value` is the complete MGL text, or the .mra path for an arcade game (loaded directly). Disc-based systems are not prepared.
    struct Prepared {
        bool isMra = false;
        std::string value;
    };
    bool prepare(const GameSystem &system, const Game &game, Prepared &out);

    // The disc images in a game's folder, in the order of a multi-disc set (Disc 1 first), as full paths. Only the best file type present
    // counts (a .cue wins over the raw tracks beside it). Empty when `folder` is not a folder or holds none.
    static std::vector<std::string> discImages(const std::string &folder);

    // The slot of the core menu a game is handed to. Normally the system's own (`system.fileIndex`, `fileType`); the Commodore 64 core has
    // two: a disk image (.d64 .g64 .t64 .d81) is mounted in drive #8 (disk slot 0, "S0"), a cartridge or tape (.crt .tap) is loaded
    // through file slot 1 ("F1"). `romPath` is the file handed over; inside a zip, the file in it counts.
    static void slotFor(const GameSystem &system, const std::string &romPath, int &index, char &type);

    // Commodore 64: after a disk was started (the core is loading), types LOAD"*",8,1 and RUN on a virtual keyboard from a helper process
    // (`mister-gui --type-keys`, which outlives the GUI), so the first program of the disk starts without a keyboard. Only for a disk image
    // of the C64 that is not a save disk; false (and nothing typed) otherwise or in a dry run. The key sequence is autoStartKeys().
    bool autoStartDisk(const GameSystem &system, const std::string &romPath);
    static bool wantsAutoStart(const GameSystem &system, const std::string &romPath);
    static std::vector<std::string> autoStartKeys();

    const std::string &lastError() const { return error_; }
    const std::string &lastMgl() const { return mgl_; }

    static constexpr const char *kMglPath = "/tmp/mister-gui.mgl";
    static constexpr const char *kCommandFifo = "/dev/MiSTer_cmd";
    // What was started last: three lines, the system's name, the file and the title. The API reads it for /status (valid only while that core runs).
    static constexpr const char *kPlayingFile = "/tmp/mister-pat-playing";

private:
    // CD games live as a folder of tracks. The library points at the folder; the core has to
    // be handed the disc file inside it. Returns `path` unchanged for ordinary ROMs.
    static std::string resolveDisc(const std::string &path);

    static std::string buildMgl(const std::string &core, const std::string &romPath, int fileIndex, char fileType);
    bool writeMgl(const std::string &core, const std::string &romPath, int fileIndex,
                  char fileType);
    bool sendCommand(const std::string &command);
    void rememberStarted(const std::string &system, const std::string &path, const std::string &title) const;

    std::string error_;
    std::string mgl_;
    bool dryRun_ = false;
    std::function<std::string(const std::string &)> resolveCore_;
    std::string coreFor(const GameSystem &system) const;
};
