#include "ScreenScraperService.h"
#include "RegionOrder.h"
#include "GameInfoStore.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <fstream>
#include <poll.h>
#include <spawn.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <zlib.h>

#include "DebugLog.h"
#include "Downloader.h"
#include "MiniJson.h"
#include "Paths.h"
#include "ScreenScraperNames.h"

extern char **environ;

namespace {

using Clock = std::chrono::steady_clock;

constexpr const char *kApiBase = "https://api.screenscraper.fr/api2/";
constexpr auto kMinSpacing = std::chrono::milliseconds(1300);
constexpr long long kMaxAnswerBytes = 12ll * 1024 * 1024;
constexpr long long kMaxVideoBytes = 64ll * 1024 * 1024;
constexpr long long kFreeSpaceMargin = 300ll * 1024 * 1024;   // always leave this much on the card

std::string escapeForCurlConfig(const std::string &value) {
    std::string out;
    for (char c : value) {
        if (c == '\\' || c == '"') out += '\\';
        out += c;
    }
    return out;
}

bool readFile(const std::string &path, std::string &out, size_t limit) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return out.size() <= limit;
}

// "Vérifier les identifiants utilisateurs" versus "... développeur": ScreenScraper uses one status
// (403) for both, and the text tells them apart.
enum class LoginProblem { Unknown, User, Developer };
LoginProblem loginProblem(const std::string &body) {
    std::string lower;
    for (char c : body) lower += char(std::tolower(static_cast<unsigned char>(c)));
    if (lower.find("utilisateur") != std::string::npos) return LoginProblem::User;
    if (lower.find("veloppeur") != std::string::npos) return LoginProblem::Developer;
    return LoginProblem::Unknown;
}

// A region's order of preference for the name shown: the chosen one, world, then the others.
int regionRank(const std::string &region, const std::string &preferred) {
    return region == preferred ? 0 : 1 + regions::rank(region);
}

std::string pickName(const JsonValue &game, const std::string &preferred) {
    std::string best;
    int bestRank = 99;
    for (const JsonValue &entry : game["noms"].items) {
        const std::string text = entry["text"].asString();
        if (text.empty()) continue;
        const int rank = regionRank(entry["region"].asString(), preferred);
        if (rank < bestRank) { best = text; bestRank = rank; }
    }
    if (best.empty()) best = game["nom"].asString();
    return best;
}

bool gameHasName(const JsonValue &game, const std::string &titleKey) {
    for (const JsonValue &entry : game["noms"].items)
        if (ScreenScraperNames::titleKey(entry["text"].asString()) == titleKey) return true;
    return !game["nom"].asString().empty() &&
           ScreenScraperNames::titleKey(game["nom"].asString()) == titleKey;
}

unsigned long fileCrc32(const std::string &path, long long &size) {
    size = 0;
    std::ifstream in(path, std::ios::binary);
    if (!in) return 0;
    unsigned long crc = crc32(0L, Z_NULL, 0);
    char buffer[16384];
    while (in) {
        in.read(buffer, sizeof(buffer));
        const std::streamsize n = in.gcount();
        if (n <= 0) break;
        crc = crc32(crc, reinterpret_cast<const Bytef *>(buffer), static_cast<uInt>(n));
        size += n;
    }
    return crc;
}

// "box-2D(eu)" -> "eu".
std::string regionOfMedia(const std::string &media) {
    const size_t open = media.find('('), close = media.find(')');
    return open == std::string::npos || close == std::string::npos || close < open ? std::string() : media.substr(open + 1, close - open - 1);
}

// The picture of one type whose region fits best, as mediaJeu.php names it ("box-2D(eu)"); empty when the game has none.
std::string pictureMedia(const JsonValue &game, const std::string &type, const std::string &preferred) {
    const JsonValue *chosen = nullptr;
    int chosenRank = 99;
    for (const JsonValue &media : game["medias"].items) {
        if (media["type"].asString() != type) continue;
        const std::string format = media["format"].asString();
        if (format != "png" && format != "jpg" && format != "jpeg") continue;
        const int rank = regionRank(media["region"].asString(), preferred);
        if (rank < chosenRank) { chosen = &media; chosenRank = rank; }
    }
    if (!chosen) return std::string();
    const std::string region = (*chosen)["region"].asString();
    return type + (region.empty() ? std::string() : "(" + region + ")");
}

// The video of a game into `result` (status Video or NoVideo): the smaller "normalized" one is preferred, the plain one is the fallback.
void chooseVideo(const JsonValue &game, ScreenScraperResult &result) {
    result.status = ScreenScraperResult::Status::NoVideo;
    for (const char *type : {"video-normalized", "video"}) {
        for (const JsonValue &media : game["medias"].items) {
            if (media["type"].asString() != type || media["format"].asString() != "mp4" || media["size"].asInteger() <= 0 ||
                media["size"].asInteger() > kMaxVideoBytes) continue;
            result.status = ScreenScraperResult::Status::Video;
            result.videoType = type;
            result.size = media["size"].asInteger();
            result.crc = std::strtoul(media["crc"].asString().c_str(), nullptr, 16);
            return;
        }
    }
}

}  // namespace

ScreenScraperService::ScreenScraperService(ScreenScraperCache &cache) : cache_(cache) {}

ScreenScraperService::~ScreenScraperService() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        stop_ = true;
        wake_.notify_all();
    }
    if (worker_.joinable()) worker_.join();
}

void ScreenScraperService::checkAccount() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (account_.state == AccountState::Checking) return;
    account_.state = AccountState::Checking;
    account_.detail = "Checking...";
    accountPending_ = true;
    if (!started_) {
        started_ = true;
        worker_ = std::thread([this] { workerLoop(); });
    }
    wake_.notify_all();
}

void ScreenScraperService::forgetAccount() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (account_.state == AccountState::Checking) return;
    account_ = Account();
    // A rejected login may be fixed by a new one; limits and a blocked version are not.
    if (loginBlocked_.load()) {
        loginBlocked_ = false;
        blockedForSession_ = false;
    }
}

ScreenScraperService::Account ScreenScraperService::account() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return account_;
}

void ScreenScraperService::request(const Request &request) {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = request;
    hasRequest_ = true;
    ++requestId_;
    currentId_ = requestId_;
    snapshot_ = Snapshot();
    snapshot_.id = requestId_;
    snapshot_.phase = Phase::Scraping;
    if (!started_) {
        started_ = true;
        worker_ = std::thread([this] { workerLoop(); });
    }
    wake_.notify_all();
}

void ScreenScraperService::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    hasRequest_ = false;
    currentId_ = ++requestId_;   // the job in progress is now stale and stops at its next check
    snapshot_ = Snapshot();
    snapshot_.id = requestId_;
}

ScreenScraperService::Snapshot ScreenScraperService::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

void ScreenScraperService::requestKept(const Request &request) {
    std::lock_guard<std::mutex> lock(mutex_);
    kept_ = request;
    hasKept_ = true;
    keptSnapshot_ = Snapshot();
    keptSnapshot_.id = kKeptId;
    keptSnapshot_.phase = Phase::Scraping;
    if (!started_) {
        started_ = true;
        worker_ = std::thread([this] { workerLoop(); });
    }
    wake_.notify_all();
}

ScreenScraperService::Snapshot ScreenScraperService::keptSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return keptSnapshot_;
}

// Id 0 is the account check, kKeptId a kept request: both are only stopped by shutdown, not by a newer game request.
bool ScreenScraperService::cancelled(unsigned id) const {
    return stop_.load() || (id != 0 && id != kKeptId && currentId_.load() != id);
}

void ScreenScraperService::setPhase(unsigned id, Phase phase) {
    std::lock_guard<std::mutex> lock(mutex_);
    Snapshot &snapshot = id == kKeptId ? keptSnapshot_ : snapshot_;
    if (snapshot.id == id) snapshot.phase = phase;
}

void ScreenScraperService::finish(unsigned id, Snapshot result) {
    std::lock_guard<std::mutex> lock(mutex_);
    Snapshot &snapshot = id == kKeptId ? keptSnapshot_ : snapshot_;
    if (snapshot.id != id) return;   // a newer request owns the snapshot
    result.id = id;
    snapshot = std::move(result);
}

void ScreenScraperService::workerLoop() {
    for (;;) {
        bool doAccount = false;
        bool doRequest = false;
        Request request;
        unsigned id = 0;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || accountPending_ || hasKept_ || hasRequest_; });
            if (stopping_) return;
            if (accountPending_) {
                accountPending_ = false;
                doAccount = true;
            } else if (hasKept_) {
                hasKept_ = false;
                request = kept_;
                id = kKeptId;
                doRequest = true;
            } else if (hasRequest_) {
                hasRequest_ = false;
                request = pending_;
                id = requestId_;
                doRequest = true;
            }
        }
        if (doAccount) runAccountCheck();
        else if (doRequest) runRequest(request, id);
    }
}

void ScreenScraperService::pause(std::chrono::milliseconds duration) {
    const auto end = Clock::now() + duration;
    while (Clock::now() < end && !stop_.load())
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

ScreenScraperService::Params ScreenScraperService::withLogin(const Params &params) const {
    Params all = params;
    all.emplace_back("devid", credentials_.devId);
    all.emplace_back("devpassword", credentials_.devPassword);
    all.emplace_back("softname", credentials_.softName);
    if (credentials_.hasUser()) {
        all.emplace_back("ssid", credentials_.userId);
        all.emplace_back("sspassword", credentials_.userPassword);
    }
    all.emplace_back("output", "json");
    return all;
}

// Learns from an HTTP status which pause, if any, applies from now on.
void ScreenScraperService::noteStatus(int status) {
    const auto now = Clock::now();
    switch (status) {
    case 429:
        blockedUntil_ = now + std::chrono::seconds(60);
        blockReason_ = "ScreenScraper asked us to slow down";
        break;
    case 430:
    case 431:
        blockedForSession_ = true;
        blockReason_ = "The daily limit of ScreenScraper is used up";
        blockResult_ = Result::AllowanceUsedUp;
        break;
    case 401:
    case 423:
        blockedUntil_ = now + std::chrono::minutes(10);
        blockReason_ = "ScreenScraper is not available right now";
        break;
    case 426:
        blockedForSession_ = true;
        blockReason_ = "ScreenScraper has blocked this version of the software";
        blockResult_ = Result::Unavailable;
        break;
    default:
        break;
    }
}

bool ScreenScraperService::gate(unsigned id, std::string &message) {
    if (blockedForSession_) { message = blockReason_.empty() ? "ScreenScraper is not available" : blockReason_; return false; }
    if (Clock::now() < blockedUntil_) { message = blockReason_; return false; }
    // At least 1.3 s since the last request, whatever it was.
    if (lastRequest_ != Clock::time_point{}) {
        const auto since = Clock::now() - lastRequest_;
        if (since < kMinSpacing)
            pause(std::chrono::duration_cast<std::chrono::milliseconds>(kMinSpacing - since));
    }
    if (cancelled(id)) { message.clear(); return false; }
    return true;
}

int ScreenScraperService::get(const std::string &endpoint, const Params &params,
                              const std::string &outPath, long long maxBytes, int timeoutSeconds,
                              unsigned id) {
    const std::string certificate = Downloader::certificateFile();
    if (certificate.empty()) {
        DebugLog::error("ScreenScraper: no certificate bundle on this system; nothing was sent");
        return 0;
    }

    // The login and every other value go to curl on standard input, never into its arguments.
    std::string config = "get\nurl = \"" + std::string(kApiBase) + endpoint + "\"\n";
    for (const auto &param : params)
        config += "data-urlencode = \"" + param.first + "=" + escapeForCurlConfig(param.second) + "\"\n";

    int toChild[2], fromChild[2];
    if (pipe(toChild) != 0) return 0;
    if (pipe(fromChild) != 0) { close(toChild[0]); close(toChild[1]); return 0; }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, toChild[0], 0);
    posix_spawn_file_actions_adddup2(&actions, fromChild[1], 1);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclose(&actions, toChild[0]);
    posix_spawn_file_actions_addclose(&actions, toChild[1]);
    posix_spawn_file_actions_addclose(&actions, fromChild[0]);
    posix_spawn_file_actions_addclose(&actions, fromChild[1]);

    const std::string timeout = std::to_string(timeoutSeconds);
    const std::string limit = std::to_string(maxBytes);
    std::vector<std::string> args = {"curl", "-sS", "-4", "--proto", "=https", "--cacert", certificate,
                                     "--connect-timeout", "12", "-m", timeout, "--max-filesize", limit,
                                     "-o", outPath, "-w", "%{http_code}", "-K", "-"};
    std::vector<char *> argv;
    for (std::string &a : args) argv.push_back(&a[0]);
    argv.push_back(nullptr);

    pid_t child = 0;
    const int spawned = posix_spawnp(&child, "curl", &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(toChild[0]);
    close(fromChild[1]);
    if (spawned != 0) {
        close(toChild[1]);
        close(fromChild[0]);
        DebugLog::error("ScreenScraper: could not start curl");
        return 0;
    }

    // Hand over the request and close, so curl sees the end of its configuration.
    signal(SIGPIPE, SIG_IGN);
    size_t written = 0;
    while (written < config.size()) {
        const ssize_t n = write(toChild[1], config.data() + written, config.size() - written);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        written += size_t(n);
    }
    close(toChild[1]);
    std::fill(config.begin(), config.end(), '\0');

    std::string status;
    bool killed = false;
    for (;;) {
        struct pollfd pfd = {fromChild[0], POLLIN, 0};
        const int ready = poll(&pfd, 1, 100);
        if (cancelled(id) && !killed) { kill(child, SIGTERM); killed = true; }
        if (ready < 0 && errno != EINTR) break;
        if (ready > 0) {
            char buffer[64];
            const ssize_t n = read(fromChild[0], buffer, sizeof(buffer));
            if (n <= 0) break;
            status.append(buffer, size_t(n));
            if (status.size() > 16) break;
        }
    }
    close(fromChild[0]);
    int wait = 0;
    waitpid(child, &wait, 0);
    if (killed) return 0;
    return std::atoi(status.c_str());
}

void ScreenScraperService::runAccountCheck() {
    credentials_ = ScreenScraperSettings::load();
    Account result;
    if (!credentials_.hasDeveloper()) {
        result.state = AccountState::NoDeveloperLogin;
        result.detail = "Developer login missing in the settings file";
    } else if (!credentials_.hasUser()) {
        result.state = AccountState::NoUserLogin;
        result.detail = "Enter your ScreenScraper user name and password";
    } else {
        std::string message;
        const unsigned id = 0;
        if (!gate(id, message)) {
            result.state = AccountState::Unavailable;
            result.detail = message.empty() ? "Stopped" : message;
        } else {
            const std::string out = cache_.directory() + "/account.tmp";
            mkdir(cache_.directory().c_str(), 0755);
            const int status = get("ssuserInfos.php", withLogin({}), out, kMaxAnswerBytes, 40, id);
            lastRequest_ = Clock::now();
            std::string body;
            readFile(out, body, size_t(kMaxAnswerBytes));
            unlink(out.c_str());
            noteStatus(status);
            if (status == 200) {
                JsonValue json;
                std::string error;
                if (parseJson(body, json, error) && json["response"]["ssuser"].isObject()) {
                    const JsonValue &user = json["response"]["ssuser"];
                    result.state = AccountState::Ok;
                    result.level = int(user["niveau"].asInteger());
                    result.maxThreads = int(user["maxthreads"].asInteger());
                    result.requestsToday = user["requeststoday"].asInteger();
                    result.maxRequestsPerDay = user["maxrequestsperday"].asInteger();
                    result.detail = "Logged in (level " + std::to_string(result.level) + ")";
                } else {
                    result.state = AccountState::Unavailable;
                    result.detail = "ScreenScraper gave an answer this software cannot read";
                }
            } else if (status == 403) {
                const LoginProblem problem = loginProblem(body);
                if (problem == LoginProblem::Developer) {
                    result.state = AccountState::DeveloperRejected;
                    result.detail = "ScreenScraper did not accept the developer login";
                } else {
                    result.state = AccountState::Rejected;
                    result.detail = "ScreenScraper did not accept your user name or password";
                }
                blockedForSession_ = true;
                loginBlocked_ = true;
                blockReason_ = result.detail;
            } else if (status == 0) {
                result.state = AccountState::Unavailable;
                result.detail = "Could not reach ScreenScraper";
            } else if (blockedForSession_) {
                result.state = AccountState::Blocked;
                result.detail = blockReason_;
            } else {
                result.state = AccountState::Unavailable;
                result.detail = blockReason_.empty() ? "ScreenScraper is not available right now" : blockReason_;
            }
        }
    }
    result.checkedAt = Clock::now();
    std::lock_guard<std::mutex> lock(mutex_);
    account_ = result;
}

ScreenScraperService::Result ScreenScraperService::blockedResult() const {
    if (loginBlocked_.load()) return Result::Refused;
    return blockedForSession_.load() ? blockResult_ : Result::Unavailable;
}

void ScreenScraperService::runRequest(const Request &request, unsigned id) {
    if (request.kind == Request::Kind::Refresh) { runRefresh(request, id); return; }
    if (request.kind == Request::Kind::Search) { runSearch(request, id); return; }
    if (request.kind == Request::Kind::Boxart || request.kind == Request::Kind::BoxartRegions) { runBoxart(request, id); return; }
    if (request.kind == Request::Kind::BoxartMedia) { runBoxartMedia(request, id); return; }
    credentials_ = ScreenScraperSettings::load();
    Snapshot done;
    const bool byId = request.refGameId > 0;
    const std::string key = storeKey(request.titleKey, request.refGameId);
    const std::string wantedRef = byId ? std::to_string(request.refGameId) : std::string();

    if (!credentials_.hasDeveloper() || !credentials_.hasUser() || request.systemId <= 0 || key.empty()) {
        done.phase = Phase::Failed;
        done.message = "ScreenScraper is not set up";
        finish(id, done);
        return;
    }

    // 1. What do we already know about this game?
    ScreenScraperResult result;
    bool known = cache_.find(request.systemKey, key, result);
    const bool infoOnly = request.kind == Request::Kind::Info;
    GameInfoStore::Info stored;
    const bool loaded = !request.infoKey.empty() &&
        GameInfoStore::load(GameInfoStore::directory(), request.infoKey, GameInfoStore::Source::ScreenScraper, stored);
    // Information of another game (the user set or took away a reference since) does not count.
    const bool haveInfo = request.infoKey.empty() || (loaded && stored.reference == wantedRef);
    // Where this game has nothing to say, what another one left does not stay.
    auto dropOtherInfo = [&] {
        if (haveInfo || stored.reference == wantedRef) return;
        GameInfoStore::Info none;
        none.reference = wantedRef;
        GameInfoStore::save(GameInfoStore::directory(), request.infoKey, GameInfoStore::Source::ScreenScraper, none,
                            static_cast<long long>(std::time(nullptr)));
    };
    if (known && result.status == ScreenScraperResult::Status::NoGame) dropOtherInfo();
    // An information request asks again for a game whose stored answer came before information was kept, and never for one it knows
    // or one ScreenScraper has no entry for.
    if (infoOnly && known && (haveInfo || result.status == ScreenScraperResult::Status::NoGame)) {
        done.phase = Phase::NotAvailable;
        done.fromStore = true;
        done.title = result.title;
        finish(id, done);
        return;
    }
    if (known && !infoOnly && result.status != ScreenScraperResult::Status::Video) {
        done.phase = Phase::NotAvailable;
        done.fromStore = true;
        done.title = result.title;
        finish(id, done);
        return;
    }

    // 2. Ask ScreenScraper. Only the answer "no such game / no video / here is a video" is stored.
    if (!known || (infoOnly && !haveInfo && result.status != ScreenScraperResult::Status::NoGame)) {
        std::string message;
        if (!gate(id, message)) {
            done.phase = Phase::Failed;
            done.message = message;
            if (!cancelled(id)) finish(id, done);
            return;
        }
        const std::string answerPath = cache_.directory() + "/answer.tmp";
        mkdir(cache_.directory().c_str(), 0755);
        // By the user's id the game is asked for on its own: it may be listed under another platform than the system's.
        const int status = byId ? get("jeuInfos.php", withLogin({{"gameid", wantedRef}}), answerPath, kMaxAnswerBytes, 60, id)
                                : get("jeuRecherche.php",
                                      withLogin({{"recherche", request.searchTitle},
                                                 {"systemeid", std::to_string(request.systemId)}}),
                                      answerPath, kMaxAnswerBytes, 60, id);
        lastRequest_ = Clock::now();
        if (cancelled(id)) { unlink(answerPath.c_str()); return; }
        std::string body;
        readFile(answerPath, body, size_t(kMaxAnswerBytes));
        unlink(answerPath.c_str());
        noteStatus(status);

        if (status == 403) {
            done.phase = Phase::Failed;
            done.message = loginProblem(body) == LoginProblem::Developer
                               ? "ScreenScraper did not accept the developer login"
                               : "ScreenScraper did not accept your login";
            blockedForSession_ = true;
            loginBlocked_ = true;
            blockReason_ = done.message;
            finish(id, done);
            return;
        }
        if (status == 404) {
            // "Not found": ScreenScraper has no game by this title for this system.
            result = ScreenScraperResult();
            result.status = ScreenScraperResult::Status::NoGame;
            result.fetched = static_cast<long long>(std::time(nullptr));
            cache_.store(request.systemKey, key, result);
            dropOtherInfo();
            done.phase = Phase::NotAvailable;
            finish(id, done);
            return;
        }
        if (status != 200) {
            done.phase = Phase::Failed;
            done.message = status == 0 ? "Could not reach ScreenScraper"
                                       : (blockReason_.empty() ? "ScreenScraper is not available right now"
                                                               : blockReason_);
            finish(id, done);
            return;
        }

        JsonValue json;
        std::string error;
        if (!parseJson(body, json, error) || !json["response"].isObject()) {
            done.phase = Phase::Failed;
            done.message = "ScreenScraper gave an answer this software cannot read";
            DebugLog::error("ScreenScraper: unreadable search answer: " + error);
            finish(id, done);
            return;
        }

        // The first game with exactly this title (the answer is ordered by likelihood).
        const JsonValue *match = nullptr;
        if (byId) {
            const JsonValue &game = json["response"]["jeu"];
            if (game.isObject() && game["id"].asInteger() > 0) match = &game;
        } else {
            for (const JsonValue &game : json["response"]["jeux"].items) {
                if (!game.isObject() || game["id"].asInteger() <= 0) continue;
                if (gameHasName(game, key)) { match = &game; break; }
            }
        }
        result = ScreenScraperResult();
        result.fetched = static_cast<long long>(std::time(nullptr));
        if (!match) {
            result.status = ScreenScraperResult::Status::NoGame;
            dropOtherInfo();
        } else {
            result.gameId = (*match)["id"].asInteger();
            result.title = pickName(*match, request.region);
            if (!request.infoKey.empty()) {
                GameInfoStore::Info info = GameInfoStore::fromScreenScraper(*match, request.region);
                info.reference = wantedRef;
                GameInfoStore::save(GameInfoStore::directory(), request.infoKey, GameInfoStore::Source::ScreenScraper, info,
                                    static_cast<long long>(std::time(nullptr)));
            }
            chooseVideo(*match, result);
        }
        cache_.store(request.systemKey, key, result);
        if (infoOnly) {
            done.phase = result.status == ScreenScraperResult::Status::NoGame ? Phase::NotAvailable : Phase::Ready;
            done.title = result.title;
            finish(id, done);
            return;
        }
        if (result.status != ScreenScraperResult::Status::Video) {
            done.phase = Phase::NotAvailable;
            done.title = result.title;
            finish(id, done);
            return;
        }
    }

    // 3. The video: already on the card, or download and check it.
    done.title = result.title;
    std::string message;
    const Result video = fetchVideo(request, id, result, message);
    if (video == Result::NotAsked) return;
    if (video == Result::Found) {
        done.phase = Phase::Ready;
        done.videoPath = cache_.videoPath(result.gameId, result.videoType);
    } else {
        done.phase = Phase::Failed;
        done.message = message;
    }
    finish(id, done);
}

ScreenScraperService::Result ScreenScraperService::fetchVideo(const Request &request, unsigned id, const ScreenScraperResult &result,
                                                              std::string &message) {
    const std::string path = cache_.videoPath(result.gameId, result.videoType);
    if (cache_.hasVideo(result.gameId, result.videoType)) {
        struct stat info {};
        // A refresh takes the video anew when ScreenScraper announces another one.
        if (request.kind != Request::Kind::Refresh || (stat(path.c_str(), &info) == 0 && info.st_size == result.size)) return Result::Found;
    }

    const long long free = cache_.freeBytes();
    if ((free >= 0 && free < result.size + kFreeSpaceMargin) ||
        !cache_.makeRoom(result.size, request.storageLimitBytes)) {
        message = "Not enough space for the video";
        return Result::Unavailable;
    }

    setPhase(id, Phase::Downloading);
    if (!gate(id, message)) return cancelled(id) ? Result::NotAsked : blockedResult();
    const std::string part = cache_.partialPath(result.gameId, result.videoType);
    const size_t slash = part.find_last_of('/');
    mkdir(cache_.directory().c_str(), 0755);
    mkdir(part.substr(0, slash).c_str(), 0755);
    const int status = get("mediaVideoJeu.php",
                           withLogin({{"systemeid", std::to_string(request.systemId)},
                                      {"jeuid", std::to_string(result.gameId)},
                                      {"media", result.videoType}}),
                           part, result.size + 1024 * 1024, 300, id);
    lastRequest_ = Clock::now();
    if (cancelled(id)) { unlink(part.c_str()); return Result::NotAsked; }
    noteStatus(status);
    if (status != 200) {
        unlink(part.c_str());
        message = status == 0 ? "The download did not finish"
                              : (blockReason_.empty() ? "ScreenScraper did not send the video" : blockReason_);
        return blockedResult();
    }

    // 4. Check what arrived: the size and CRC ScreenScraper reported, and an MP4 header.
    setPhase(id, Phase::Verifying);
    long long size = 0;
    const unsigned long crc = fileCrc32(part, size);
    bool headerOk = false;
    {
        std::ifstream in(part, std::ios::binary);
        char head[12] = {0};
        in.read(head, sizeof(head));
        headerOk = in.gcount() >= 8 && std::memcmp(head + 4, "ftyp", 4) == 0;
    }
    if (cancelled(id)) { unlink(part.c_str()); return Result::NotAsked; }
    const bool crcKnown = result.crc != 0;
    if (!headerOk || size != result.size || (crcKnown && crc != result.crc)) {
        unlink(part.c_str());
        DebugLog::error("ScreenScraper: a downloaded video did not match what was announced");
        message = "The downloaded video did not verify";
        return Result::Unavailable;
    }
    if (std::rename(part.c_str(), path.c_str()) != 0) {
        unlink(part.c_str());
        message = "Could not save the video";
        return Result::Unavailable;
    }
    return Result::Found;
}

ScreenScraperService::Result ScreenScraperService::lookUp(const Request &request, unsigned id, JsonValue &json, const JsonValue *&match,
                                                          std::string &message) {
    match = nullptr;
    const bool byId = request.refGameId > 0;
    const bool byRom = !byId && !request.romName.empty();
    if (!gate(id, message)) return cancelled(id) ? Result::NotAsked : blockedResult();
    const std::string answerPath = cache_.directory() + "/lookup-answer.tmp";
    mkdir(cache_.directory().c_str(), 0755);
    const Params search = byId ? Params{{"gameid", std::to_string(request.refGameId)}}
                        : byRom ? Params{{"romnom", request.romName}, {"systemeid", std::to_string(request.systemId)}, {"romtype", "rom"}}
                                : Params{{"recherche", request.searchTitle}, {"systemeid", std::to_string(request.systemId)}};
    const int status = get(byRom || byId ? "jeuInfos.php" : "jeuRecherche.php", withLogin(search), answerPath, kMaxAnswerBytes, 60, id);
    lastRequest_ = Clock::now();
    if (cancelled(id)) { unlink(answerPath.c_str()); return Result::NotAsked; }
    std::string body;
    readFile(answerPath, body, size_t(kMaxAnswerBytes));
    unlink(answerPath.c_str());
    noteStatus(status);
    if (status == 403) {
        blockedForSession_ = true;
        loginBlocked_ = true;
        blockReason_ = loginProblem(body) == LoginProblem::Developer ? "ScreenScraper did not accept the developer login" : "ScreenScraper did not accept your login";
        message = blockReason_;
        return Result::Refused;
    }
    if (status == 404) return Result::NoMatch;   // no such game
    if (status != 200) {
        message = status == 0 ? "Could not reach ScreenScraper" : (blockReason_.empty() ? "ScreenScraper is not available right now" : blockReason_);
        return blockedResult();
    }
    std::string error;
    if (!parseJson(body, json, error) || !json["response"].isObject()) {
        message = "ScreenScraper gave an answer this software cannot read";
        return Result::Unavailable;
    }
    if (byRom || byId) {
        const JsonValue &game = json["response"]["jeu"];
        if (game.isObject() && game["id"].asInteger() > 0) match = &game;
    } else {
        for (const JsonValue &game : json["response"]["jeux"].items)
            if (game.isObject() && game["id"].asInteger() > 0 && gameHasName(game, request.titleKey)) { match = &game; break; }
    }
    return match ? Result::Found : Result::NoMatch;
}

ScreenScraperService::Result ScreenScraperService::fetchPicture(const Request &request, unsigned id, long long gameId, const std::string &mediaName,
                                                                const std::string &outPath, std::string &message) {
    setPhase(id, Phase::Downloading);
    if (!gate(id, message)) return cancelled(id) ? Result::NotAsked : blockedResult();
    const std::string part = outPath + ".part";
    const int status = get("mediaJeu.php",
                           withLogin({{"systemeid", std::to_string(request.systemId)}, {"jeuid", std::to_string(gameId)}, {"media", mediaName}}),
                           part, 12ll * 1024 * 1024, 60, id);
    lastRequest_ = Clock::now();
    if (cancelled(id)) { unlink(part.c_str()); return Result::NotAsked; }
    noteStatus(status);
    struct stat info {};
    if (status != 200 || stat(part.c_str(), &info) != 0 || info.st_size < 64) {
        unlink(part.c_str());
        message = status == 0 ? "The download did not finish" : (blockReason_.empty() ? "ScreenScraper did not send the picture" : blockReason_);
        return blockedResult();
    }
    if (std::rename(part.c_str(), outPath.c_str()) != 0) {
        unlink(part.c_str());
        message = "Could not save the picture";
        return Result::Unavailable;
    }
    return Result::Found;
}

void ScreenScraperService::runSearch(const Request &request, unsigned id) {
    credentials_ = ScreenScraperSettings::load();
    Snapshot done;
    done.phase = Phase::Ready;
    std::string message;
    const auto end = [&](Result result) {
        done.search = result;
        done.message = message;
        finish(id, done);
    };
    if (!credentials_.hasDeveloper() || !credentials_.hasUser() || request.searchTitle.empty()) { message = "ScreenScraper is not set up"; end(Result::Unavailable); return; }
    if (!gate(id, message)) { end(blockedResult()); return; }
    const std::string answerPath = cache_.directory() + "/search-answer.tmp";
    mkdir(cache_.directory().c_str(), 0755);
    Params search{{"recherche", request.searchTitle}};
    if (request.systemId > 0) search.push_back({"systemeid", std::to_string(request.systemId)});
    const int status = get("jeuRecherche.php", withLogin(search), answerPath, kMaxAnswerBytes, 60, id);
    lastRequest_ = Clock::now();
    std::string body;
    readFile(answerPath, body, size_t(kMaxAnswerBytes));
    unlink(answerPath.c_str());
    noteStatus(status);
    if (status == 404) { end(Result::NoMatch); return; }
    if (status != 200) {
        message = status == 0 ? "Could not reach ScreenScraper" : "ScreenScraper is not available right now";
        end(status == 403 ? Result::Refused : blockedResult());
        return;
    }
    JsonValue json;
    std::string error;
    if (!parseJson(body, json, error) || !json["response"].isObject()) {
        message = "ScreenScraper gave an answer this software cannot read";
        end(Result::Unavailable);
        return;
    }
    for (const JsonValue &game : json["response"]["jeux"].items) {
        if (!game.isObject() || game["id"].asInteger() <= 0 || done.matches.size() >= 20) continue;
        SourceMatch match;
        match.id = game["id"].asInteger();
        match.platformId = game["systeme"]["id"].asInteger(0);
        match.platform = GameInfoStore::plainText(game["systeme"]["text"].asString());
        match.name = GameInfoStore::plainText(pickName(game, request.region));
        match.developer = GameInfoStore::plainText(game["developpeur"]["text"].asString());
        match.year = GameInfoStore::fromScreenScraper(game, request.region).year;
        done.matches.push_back(match);
    }
    end(done.matches.empty() ? Result::NoMatch : Result::Found);
}

void ScreenScraperService::runRefresh(const Request &request, unsigned id) {
    credentials_ = ScreenScraperSettings::load();
    Snapshot done;
    done.phase = Phase::Scraping;
    done.info = request.wantInfo ? Result::Pending : Result::NotAsked;
    done.video = request.wantVideo ? Result::Pending : Result::NotAsked;
    done.cover = request.outPath.empty() ? Result::NotAsked : Result::Pending;
    done.screenshots = request.shotBase.empty() ? Result::NotAsked : Result::Pending;
    Result *const all[] = {&done.info, &done.video, &done.cover, &done.screenshots};
    auto publish = [&] {
        std::lock_guard<std::mutex> lock(mutex_);
        done.id = id;
        keptSnapshot_ = done;
    };
    auto close = [&](Result rest) {
        bool failed = false;
        for (Result *r : all) {
            if (*r == Result::Pending) *r = rest;
            failed = failed || *r == Result::Refused || *r == Result::AllowanceUsedUp || *r == Result::Unavailable;
        }
        done.phase = failed ? Phase::Failed : Phase::Ready;
        finish(id, done);
    };
    auto note = [&](const std::string &message) { if (!message.empty()) done.message = message; };
    publish();

    if (!credentials_.hasDeveloper() || !credentials_.hasUser()) { done.message = "ScreenScraper is not set up"; close(Result::Refused); return; }
    if (request.systemId <= 0) { done.message = "ScreenScraper has no platform for this system; name the game with a reference"; close(Result::NoMatch); return; }

    JsonValue json;
    const JsonValue *game = nullptr;
    std::string message;
    const Result found = lookUp(request, id, json, game, message);
    if (found == Result::NotAsked) return;
    if (found != Result::Found) { note(message); close(found); return; }
    done.title = pickName(*game, request.region);
    const long long gameId = (*game)["id"].asInteger();
    const std::string wantedRef = request.refGameId > 0 ? std::to_string(request.refGameId) : std::string();

    if (request.wantInfo) {
        GameInfoStore::Info info = GameInfoStore::fromScreenScraper(*game, request.region), stored;
        info.reference = wantedRef;
        // A field the answer no longer has keeps its value, unless what is stored is of another game.
        if (GameInfoStore::load(GameInfoStore::directory(), request.infoKey, GameInfoStore::Source::ScreenScraper, stored) && stored.reference == wantedRef) {
            const auto keep = [](std::string &field, const std::string &old) { if (field.empty()) field = old; };
            keep(info.overview, stored.overview);
            keep(info.developer, stored.developer);
            keep(info.publisher, stored.publisher);
            keep(info.genre, stored.genre);
            keep(info.year, stored.year);
            keep(info.players, stored.players);
            keep(info.rating, stored.rating);
        }
        if (info.empty()) done.info = Result::NoMatch;
        else done.info = GameInfoStore::save(GameInfoStore::directory(), request.infoKey, GameInfoStore::Source::ScreenScraper, info,
                                             static_cast<long long>(std::time(nullptr))) ? Result::Found : Result::Unavailable;
        publish();
    }

    // What the preview knows about the video; a stored video is not forgotten because this answer has none.
    ScreenScraperResult result, before;
    result.gameId = gameId;
    result.title = done.title;
    result.fetched = static_cast<long long>(std::time(nullptr));
    chooseVideo(*game, result);
    const std::string key = storeKey(request.titleKey, request.refGameId);
    if (result.status == ScreenScraperResult::Status::Video || !cache_.find(request.systemKey, key, before) ||
        before.status != ScreenScraperResult::Status::Video)
        cache_.store(request.systemKey, key, result);

    if (request.wantVideo) {
        message.clear();
        done.video = result.status == ScreenScraperResult::Status::Video ? fetchVideo(request, id, result, message) : Result::NoMatch;
        if (done.video == Result::NotAsked) return;
        note(message);
        publish();
    }

    if (!request.outPath.empty()) {
        const std::string media = pictureMedia(*game, "box-2D", request.artRegion());
        message.clear();
        done.imageRegion = regionOfMedia(media);
        done.cover = media.empty() ? Result::NoMatch : fetchPicture(request, id, gameId, media, request.outPath, message);
        if (done.cover == Result::NotAsked) return;
        note(message);
    }

    if (!request.shotBase.empty()) {
        Result shots = Result::NoMatch;
        for (const char *type : {"ss", "sstitle"}) {   // a picture from the game, then its title screen
            const std::string media = pictureMedia(*game, type, request.artRegion());
            if (media.empty()) continue;
            const std::string path = request.shotBase + std::to_string(done.shots.size() + 1);
            message.clear();
            const Result one = fetchPicture(request, id, gameId, media, path, message);
            if (one == Result::NotAsked) return;
            note(message);
            if (one == Result::Found) done.shots.push_back(path);
            if (one == Result::Found || done.shots.empty()) shots = one;
        }
        done.screenshots = shots;
    }
    close(Result::NoMatch);
}

// The front cover of one game: ask for the game (by title and system, or by ROM name for Arcade), pick the "box-2D" picture whose region fits
// best, download it. The same rules as for a video (one request at a time, 1.3 s apart, pauses after 429 / 430 / 431 / 401 / 423, no retries).
void ScreenScraperService::runBoxart(const Request &request, unsigned id) {
    credentials_ = ScreenScraperSettings::load();
    Snapshot done;
    auto fail = [&](const std::string &message) {
        done = Snapshot();
        done.phase = Phase::Failed;
        done.message = message;
        if (!cancelled(id)) finish(id, done);
    };
    const bool byId = request.refGameId > 0;
    const bool byRom = !byId && !request.romName.empty();
    const bool listOnly = request.kind == Request::Kind::BoxartRegions;
    if (!credentials_.hasDeveloper() || !credentials_.hasUser() || request.systemId <= 0 || (request.outPath.empty() && !listOnly) ||
        (byRom || byId ? false : request.titleKey.empty())) {
        fail("ScreenScraper is not set up");
        return;
    }

    // 1. The game.
    std::string message;
    JsonValue json;
    const JsonValue *match = nullptr;
    const Result found = lookUp(request, id, json, match, message);
    if (found == Result::NotAsked) return;
    if (found == Result::NoMatch) { done.phase = Phase::NotAvailable; finish(id, done); return; }
    if (found != Result::Found) { fail(message); return; }
    done.title = pickName(*match, request.region);

    if (listOnly) {   // the picker: which regions have a front cover, the preferred one first, then world, us, eu, jp, the rest
        std::vector<std::pair<int, std::string>> found;
        for (const JsonValue &media : (*match)["medias"].items) {
            if (media["type"].asString() != "box-2D") continue;
            const std::string format = media["format"].asString();
            if (format != "png" && format != "jpg" && format != "jpeg") continue;
            const std::string region = media["region"].asString();
            if (region.empty() || std::any_of(found.begin(), found.end(), [&](const std::pair<int, std::string> &f) { return f.second == region; })) continue;
            found.push_back({regionRank(region, request.artRegion()), region});
        }
        std::stable_sort(found.begin(), found.end(), [](const std::pair<int, std::string> &a, const std::pair<int, std::string> &b) { return a.first < b.first; });
        if (found.empty()) { done.phase = Phase::NotAvailable; finish(id, done); return; }
        for (const auto &f : found) done.regions.push_back(f.second);
        done.gameId = int((*match)["id"].asInteger());
        done.phase = Phase::Ready;
        finish(id, done);
        return;
    }

    // 2. The picture: type "box-2D", the region that fits best (the chosen one, then world, then any).
    std::string media = pictureMedia(*match, "box-2D", request.artRegion());
    if (request.onlyRegion && !media.empty() && !regions::fits(regionOfMedia(media), request.artRegion())) {
        std::string fitting;   // a country's own cover ("fr") where the region has none of its own
        for (const JsonValue &item : (*match)["medias"].items) {
            const std::string region = item["region"].asString(), format = item["format"].asString();
            if (item["type"].asString() == "box-2D" && (format == "png" || format == "jpg" || format == "jpeg") && regions::fits(region, request.artRegion())) {
                fitting = "box-2D(" + region + ")";
                break;
            }
        }
        media = fitting;
    }
    if (media.empty()) { done.phase = Phase::NotAvailable; finish(id, done); return; }   // the game is known, it has no front cover

    // 3. Download it next to its destination, then move it into place.
    const Result picture = fetchPicture(request, id, (*match)["id"].asInteger(), media, request.outPath, message);
    if (picture == Result::NotAsked) return;
    if (picture != Result::Found) { fail(message); return; }
    done.phase = Phase::Ready;
    done.imagePath = request.outPath;
    done.imageRegion = regionOfMedia(media);
    finish(id, done);
}

// One front cover of a game already found (BoxartRegions): the region asked for, downloaded to Request::outPath.
void ScreenScraperService::runBoxartMedia(const Request &request, unsigned id) {
    credentials_ = ScreenScraperSettings::load();
    Snapshot done;
    auto fail = [&](const std::string &message) {
        done = Snapshot();
        done.phase = Phase::Failed;
        done.message = message;
        if (!cancelled(id)) finish(id, done);
    };
    if (!credentials_.hasDeveloper() || !credentials_.hasUser() || request.systemId <= 0 || request.gameId <= 0 || request.outPath.empty()) {
        fail("ScreenScraper is not set up");
        return;
    }
    std::string message;
    const std::string mediaName = "box-2D" + (request.mediaRegion.empty() ? std::string() : "(" + request.mediaRegion + ")");
    const Result picture = fetchPicture(request, id, request.gameId, mediaName, request.outPath, message);
    if (picture == Result::NotAsked) return;
    if (picture != Result::Found) { fail(message); return; }
    done.phase = Phase::Ready;
    done.imagePath = request.outPath;
    finish(id, done);
}
