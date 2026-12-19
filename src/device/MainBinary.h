#pragma once

// The MiSTer Main program of this installation (`<root>/MiSTer_gui`): the binary that /etc/inittab's stock MiSTer hands over to
// (`main=` in MiSTer.ini). Since 0.9.1 it is the RetroAchievements-capable Main (odelot's fork, rebased on upstream, plus the GUI patch),
// shipped as an asset of every release and replaced by every update, by Settings -> System -> MiSTer Main and by
// tools/install-update.sh, all through the checks here.
//
// What replaces it is checked before it is used, because this file boots the MiSTer: the SHA-256 from the release's SHA256SUMS, a 32-bit
// ARM hard-float ELF, a plausible size, and the loader-error handling string the patch carries. The old file is kept as
// `MiSTer_gui.previous` (one generation) and the new one goes in with one rename, so a power loss leaves either file whole.
// The caller holds the update lock (UpdateInstaller's) or is the only writer.

#include <atomic>
#include <functional>
#include <map>
#include <string>

#include "ReleaseInfo.h"
#include "VerifiedDownloader.h"

namespace MainBinary {

struct Paths {
    std::string root = "/media/fat/mister-pat";
    std::string installed() const { return root + "/MiSTer_gui"; }
    std::string previous() const { return root + "/MiSTer_gui.previous"; }
    std::string incoming() const { return root + "/MiSTer_gui.new"; }
};

// The build stamp the Main carries ("$VER:261218" -> "261218"); empty if the file is missing or has none.
std::string stampOf(const std::string &path);

enum class Compare { Same, Different, Missing, Unreadable };

// The installed file against the release's hash. No write.
Compare compare(const Paths &paths, const std::string &expectedHash, std::string &error, const std::atomic<bool> *cancel = nullptr);

// Structural checks of a Main binary (ELF, 32-bit little-endian ARM, hard-float, 1..16 MB, carries the loader-error string).
bool validate(const std::string &path, std::string &error);

// Puts a staged, already downloaded file in place: hash, validate, keep the old one as .previous, rename. `staged` may be the incoming file.
bool commit(const Paths &paths, const std::string &staged, const std::string &expectedHash, std::string &error);

struct Result {
    enum class Code { Installed, AlreadyCurrent, Cancelled, Failed };
    Code code = Code::Failed;
    std::string message;     // plain words, for the page
    std::string detail;      // the technical reason
    bool ok() const { return code == Code::Installed || code == Code::AlreadyCurrent; }
};

// Downloads `tag`'s MiSTer_gui, verifies and commits it. Does nothing when the installed file already has `expectedHash`.
Result install(const Paths &paths, const std::string &tag, const std::string &expectedHash, const VerifiedDownloader &downloader,
               const std::atomic<bool> &cancel, const std::function<void(uint64_t)> &progress);

// The newest release's tag and its SHA256SUMS entries (hash of MiSTer_gui included), taken the way UpdateService does it: the GitHub reply,
// then release-info.txt and SHA256SUMS of that tag, release-info.txt checked against SHA256SUMS. No version comparison: the Main is
// compared by hash, whatever library version runs.
struct Latest {
    std::string tag;
    std::string mainHash;
    std::string notes;
};
bool lookupLatest(const Paths &paths, const VerifiedDownloader &downloader, const std::atomic<bool> &cancel, Latest &out, std::string &error);

}  // namespace MainBinary
