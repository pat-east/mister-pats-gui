#include "RommImport.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

#include "DebugLog.h"
#include "MiniJson.h"
#include "Paths.h"
#include "RommClient.h"
#include "RommPlatforms.h"

namespace {

const char *kScratch = MISTER_PAT_ROOT "/game-info-romm.part";
constexpr size_t kPage = 250;
constexpr size_t kMaxRomsPerPlatform = 100000;

std::string readFile(const std::string &path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The answer of one GET as JSON. False with a reason in plain words.
bool fetchJson(const RommCredentials &login, const std::string &path, const std::atomic<bool> &cancel, JsonValue &out, std::string &why) {
    int status = 0;
    std::string error;
    const bool got = RommClient::get(login, path, kScratch, status, 16u * 1024u * 1024u, 60, &cancel, &error);
    const std::string body = got ? readFile(kScratch) : std::string();
    unlink(kScratch);
    if (cancel.load()) { why = "Stopped."; return false; }
    if (status == 401 || status == 403) { why = "RomM did not accept the login. Check it in Settings, Game data, RomM."; return false; }
    if (!got && status == 0) { why = "Could not reach your RomM server. Check its address and that it is running."; return false; }
    if (status != 200) { why = "Your RomM server answered with an error (HTTP " + std::to_string(status) + ")."; return false; }
    std::string parseError;
    if (!parseJson(body, out, parseError)) { why = "Your RomM server sent an answer that could not be read."; return false; }
    return true;
}

}  // namespace

RommImport::~RommImport() {
    cancel_.store(true);
    join();
}

void RommImport::join() {
    if (worker_.joinable()) worker_.join();
}

void RommImport::begin(const RommCredentials &login, std::vector<System> systems, const std::string &directory) {
    cancel_.store(true);
    join();
    cancel_.store(false);
    platformsDone_ = 0;
    platformsTotal_ = 0;
    ok_ = false;
    error_.clear();
    systemsWritten_ = games_ = rated_ = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        current_.clear();
    }
    running_.store(true);
    worker_ = std::thread(&RommImport::run, this, login, std::move(systems), directory);
}

void RommImport::cancel() {
    cancel_.store(true);
    join();
}

float RommImport::progress() const {
    const size_t total = platformsTotal_.load();
    if (!running_.load()) return 1.0f;
    return total == 0 ? 0.0f : std::min(1.0f, float(platformsDone_.load()) / float(total));
}

std::string RommImport::statusLine() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (current_.empty()) return "Asking your RomM server\xE2\x80\xA6";
    return "Reading " + current_ + " from RomM (" + std::to_string(platformsDone_.load() + 1) + " of " +
           std::to_string(platformsTotal_.load()) + ")\xE2\x80\xA6";
}

void RommImport::run(RommCredentials login, std::vector<System> systems, std::string directory) {
    RommGameList games;   // reads the MGLs among them
    for (size_t s = 0; s < systems.size(); ++s) {
        for (const std::string &path : systems[s].paths) {
            if (cancel_.load()) break;
            games.add(s, path);
        }
        systems[s].paths.clear();
        systems[s].paths.shrink_to_fit();
    }

    std::string why;
    JsonValue platforms;
    std::vector<std::vector<RommIndex::Entry>> found(systems.size());
    std::vector<rommplatforms::System> known;
    for (const System &s : systems) known.push_back({s.key, s.name});
    bool failed = !fetchJson(login, "/api/platforms", cancel_, platforms, why);
    if (!failed && !platforms.isArray()) { failed = true; why = "Your RomM server sent no list of platforms."; }

    if (!failed) {
        std::vector<const JsonValue *> wanted;
        for (const JsonValue &p : platforms.items) {
            if (p["id"].asInteger() <= 0) continue;
            if (p["rom_count"].isNumber() && p["rom_count"].asInteger() == 0) continue;
            wanted.push_back(&p);
        }
        platformsTotal_ = wanted.size();
        for (const JsonValue *p : wanted) {
            if (cancel_.load()) { failed = true; why = "Stopped."; break; }
            std::string name = (*p)["display_name"].asString();
            if (name.empty()) name = (*p)["name"].asString();
            if (name.empty()) name = (*p)["slug"].asString();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                current_ = name;
            }
            // Every ROM of the platform, with the systems its file name matches.
            std::vector<std::vector<RommGameList::Match>> roms;
            std::map<size_t, size_t> hits;   // system -> matching ROMs
            size_t seen = 0;                 // ROMs of the platform
            const std::string id = std::to_string((*p)["id"].asInteger());
            for (size_t offset = 0; offset < kMaxRomsPerPlatform; offset += kPage) {
                JsonValue page;
                const std::string path = "/api/roms?platform_ids=" + id + "&limit=" + std::to_string(kPage) + "&offset=" +
                                         std::to_string(offset) + "&order_by=id&order_dir=asc&with_char_index=false&with_rom_id_index=false"
                                         "&with_total=false&with_files=false&with_provider_metadata=false";
                if (!fetchJson(login, path, cancel_, page, why)) { failed = true; break; }
                // RomM 3 sent a plain list (no pages), later versions {items, total, limit, offset}.
                const JsonValue &items = page.isArray() ? page : page["items"];
                for (const JsonValue &rom : items.items) {
                    RommIndex::Entry e;
                    if (!RommIndex::fromJson(rom, e)) continue;
                    ++seen;
                    std::vector<RommGameList::Match> match = games.match(e);
                    if (match.empty()) continue;
                    for (const RommGameList::Match &m : match) ++hits[m.system];
                    roms.push_back(std::move(match));
                }
                if (page.isArray() || items.items.size() < kPage) break;
            }
            if (failed) break;
            if (!hits.empty()) {
                const std::vector<std::string> names{(*p)["slug"].asString(), (*p)["fs_slug"].asString(), (*p)["name"].asString(), (*p)["display_name"].asString()};
                const std::vector<size_t> to = rommplatforms::systemsFor(names, seen, hits, known);
                for (const size_t system : to) {
                    for (auto &rom : roms)
                        for (RommGameList::Match &m : rom)
                            if (m.system == system)
                                for (RommIndex::Entry &e : m.entries) found[system].push_back(std::move(e));
                    DebugLog::info("RomM: " + name + ": " + std::to_string(hits[system]) + " of " + std::to_string(seen) + " games go to " + systems[system].key);
                }
                if (to.empty()) DebugLog::info("RomM: " + name + ": none of your systems (" + std::to_string(roms.size()) + " of " + std::to_string(seen) + " games have the name of one)");
            }
            ++platformsDone_;
        }
    }

    // Written even after a stop or an error: the platforms read completely stay, as the other sources' results do. After a complete
    // run a system with nothing on the server loses an old file.
    {
        mkdir(directory.c_str(), 0755);
        size_t written = 0, matched = 0, rated = 0;
        bool writeFailed = false;
        for (size_t s = 0; s < systems.size(); ++s) {
            const std::string file = RommIndex::cacheFile(directory, systems[s].key);
            if (found[s].empty()) {
                if (!failed) unlink(file.c_str());
                continue;
            }
            if (!RommIndex::write(file, found[s])) { writeFailed = true; continue; }
            ++written;
            std::set<long long> counted;   // a ROM stored under several names is one game
            for (const RommIndex::Entry &e : found[s]) {
                if (!counted.insert(e.id).second) continue;
                ++matched;
                rated += e.meta.rating.empty() ? 0 : 1;
            }
        }
        std::lock_guard<std::mutex> lock(mutex_);
        systemsWritten_ = written;
        games_ = matched;
        rated_ = rated;
        if (writeFailed && why.empty()) why = "Could not save the RomM information on the card.";
        if (!failed && written == 0 && why.empty()) why = "None of the games on your RomM server has the file name of one of your games.";
        ok_ = written > 0 && !writeFailed;   // a stop or a failure part way: what was written still counts, the error says the rest
        error_ = why;
    }
    DebugLog::info("RomM: game info done, " + std::to_string(systemsWritten_) + " systems, " + std::to_string(games_) + " games" +
                   (error_.empty() ? std::string() : "; " + error_));
    running_.store(false);
}
