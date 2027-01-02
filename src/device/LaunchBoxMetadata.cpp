#include "LaunchBoxMetadata.h"

#include <strings.h>
#include <zlib.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "SafeFileWrite.h"

namespace {

struct Platform { const char *key, *platform; };

// MiSTer system -> the database's platform. Systems the database has no platform for are not listed (they get no rating from it).
const Platform kPlatforms[] = {
    {"Arcade", "Arcade"},
    {"3DO", "3DO Interactive Multiplayer"},
    {"AO486", "MS-DOS"},
    {"PCXT", "MS-DOS"},
    {"ATARI5200", "Atari 5200"},
    {"ATARI7800", "Atari 7800"},
    {"ATARI800", "Atari 800"},
    {"Amiga", "Commodore Amiga"},
    {"AmigaCD32", "Commodore Amiga CD32"},
    {"Amstrad", "Amstrad CPC"},
    {"Arcadia", "Emerson Arcadia 2001"},
    {"Atari2600", "Atari 2600"},
    {"AtariLynx", "Atari Lynx"},
    {"AtariST", "Atari ST"},
    {"C128", "Commodore 128"},
    {"C16", "Commodore Plus 4"},
    {"C64", "Commodore 64"},
    {"CD-i", "Philips CD-i"},
    {"Casio_PV-1000", "Casio PV-1000"},
    {"ChannelF", "Fairchild Channel F"},
    {"Coleco", "ColecoVision"},
    {"CreatiVision", "VTech CreatiVision"},
    {"FDS", "Nintendo Famicom Disk System"},
    {"GAMEBOY", "Nintendo Game Boy"},
    {"GAMEBOY2P", "Nintendo Game Boy"},
    {"GBA", "Nintendo Game Boy Advance"},
    {"GBA2P", "Nintendo Game Boy Advance"},
    {"GBC", "Nintendo Game Boy Color"},
    {"GameCom", "Tiger Game.com"},
    {"GameGear", "Sega Game Gear"},
    {"GameGear2P", "Sega Game Gear"},
    {"Intellivision", "Mattel Intellivision"},
    {"Jaguar", "Atari Jaguar"},
    {"MSX", "Microsoft MSX"},
    {"MSX1", "Microsoft MSX"},
    {"MacLC", "Apple Mac OS"},
    {"MegaCD", "Sega CD"},
    {"MegaDrive", "Sega Genesis"},
    {"N64", "Nintendo 64"},
    {"NEOGEO", "SNK Neo Geo AES"},
    {"NES", "Nintendo Entertainment System"},
    {"NGPC", "SNK Neo Geo Pocket Color"},
    {"NeoGeo-CD", "SNK Neo Geo CD"},
    {"NeoGeoPocket", "SNK Neo Geo Pocket"},
    {"NeoGeoPocket-Color", "SNK Neo Geo Pocket Color"},
    {"ODYSSEY2", "Magnavox Odyssey 2"},
    {"PET2001", "Commodore PET"},
    {"PSX", "Sony Playstation"},
    {"PokemonMini", "Nintendo Pokemon Mini"},
    {"S32X", "Sega 32X"},
    {"SCV", "Epoch Super Cassette Vision"},
    {"SG1000", "Sega SG-1000"},
    {"SGB", "Nintendo Game Boy"},
    {"SMS", "Sega Master System"},
    {"SNES", "Super Nintendo Entertainment System"},
    {"SVI328", "Spectravideo"},
    {"Saturn", "Sega Saturn"},
    {"Spectrum", "Sinclair ZX Spectrum"},
    {"Studio-II", "RCA Studio II"},
    {"SuperVision", "Watara Supervision"},
    {"TGFX16", "NEC TurboGrafx-16"},
    {"TGFX16-CD", "NEC TurboGrafx-CD"},
    {"TRS-80", "Tandy TRS-80"},
    {"VECTREX", "GCE Vectrex"},
    {"VIC20", "Commodore VIC-20"},
    {"Vectrex", "GCE Vectrex"},
    {"VirtualBoy", "Nintendo Virtual Boy"},
    {"WonderSwan", "WonderSwan"},
    {"WonderSwanColor", "WonderSwan Color"},
    {"X68000", "Sharp X68000"},
    {"ZX81", "Sinclair ZX-81"},
    {"ZXNext", "Sinclair ZX Spectrum"},
};

uint16_t rd16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t rd32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// Where the deflated bytes of `want` start inside the archive and how many there are (read from the central directory).
bool findEntry(FILE *f, const char *want, uint64_t &dataOff, uint64_t &compSize) {
    if (std::fseek(f, 0, SEEK_END) != 0) return false;
    const long size = std::ftell(f);
    const long tailLen = size < 65558 ? size : 65558;
    if (tailLen < 22) return false;
    std::vector<uint8_t> tail(static_cast<size_t>(tailLen));
    std::fseek(f, size - tailLen, SEEK_SET);
    if (std::fread(tail.data(), 1, tail.size(), f) != tail.size()) return false;
    long eocd = -1;
    for (long i = tailLen - 22; i >= 0; --i)
        if (tail[size_t(i)] == 'P' && tail[size_t(i) + 1] == 'K' && tail[size_t(i) + 2] == 5 && tail[size_t(i) + 3] == 6) { eocd = i; break; }
    if (eocd < 0) return false;
    const uint32_t cdSize = rd32(&tail[size_t(eocd) + 12]), cdOff = rd32(&tail[size_t(eocd) + 16]);
    if (cdOff >= uint32_t(size) || cdSize > 16u * 1024 * 1024) return false;
    std::vector<uint8_t> cd(static_cast<size_t>(cdSize));
    std::fseek(f, long(cdOff), SEEK_SET);
    if (std::fread(cd.data(), 1, cd.size(), f) != cd.size()) return false;
    for (size_t p = 0; p + 46 <= cd.size();) {
        if (rd32(&cd[p]) != 0x02014b50) break;
        const uint16_t nameLen = rd16(&cd[p + 28]), extraLen = rd16(&cd[p + 30]), commentLen = rd16(&cd[p + 32]);
        if (p + 46u + nameLen > cd.size()) break;
        const std::string name(reinterpret_cast<const char *>(&cd[p + 46]), nameLen);
        if (name == want) {
            if (rd16(&cd[p + 10]) != 8) return false;   // not deflated
            compSize = rd32(&cd[p + 20]);
            const uint32_t localOffset = rd32(&cd[p + 42]);
            uint8_t local[30];
            std::fseek(f, long(localOffset), SEEK_SET);
            if (std::fread(local, 1, 30, f) != 30 || rd32(local) != 0x04034b50) return false;
            dataOff = uint64_t(localOffset) + 30 + rd16(local + 26) + rd16(local + 28);
            return compSize > 0;
        }
        p += 46u + nameLen + extraLen + commentLen;
    }
    return false;
}

std::string decode(const std::string &s) {
    if (s.find('&') == std::string::npos) return s;
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { o += s[i]; continue; }
        const size_t e = s.find(';', i);
        if (e == std::string::npos || e - i > 8) { o += s[i]; continue; }
        const std::string ent = s.substr(i + 1, e - i - 1);
        if (ent == "amp") o += '&';
        else if (ent == "lt") o += '<';
        else if (ent == "gt") o += '>';
        else if (ent == "quot") o += '"';
        else if (ent == "apos") o += '\'';
        else if (ent.size() > 1 && ent[0] == '#') {
            const long c = ent[1] == 'x' ? std::strtol(ent.c_str() + 2, nullptr, 16) : std::strtol(ent.c_str() + 1, nullptr, 10);
            if (c <= 0) { o += s[i]; continue; }
            if (c < 0x80) o += char(c);
            else if (c < 0x800) { o += char(0xC0 | (c >> 6)); o += char(0x80 | (c & 63)); }
            else if (c < 0x10000) { o += char(0xE0 | (c >> 12)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
            else { o += char(0xF0 | (c >> 18)); o += char(0x80 | ((c >> 12) & 63)); o += char(0x80 | ((c >> 6) & 63)); o += char(0x80 | (c & 63)); }
        } else { o += s[i]; continue; }
        i = e;
    }
    return o;
}

// The text of the first <tag>..</tag> in a block, with the columns of the cache file protected (no tab, no line break).
std::string field(const std::string &block, const char *tag) {
    const std::string open = std::string("<") + tag + ">";
    size_t a = block.find(open);
    if (a == std::string::npos) return std::string();
    a += open.size();
    const size_t b = block.find("</", a);
    if (b == std::string::npos) return std::string();
    std::string v = decode(block.substr(a, b - a));
    for (char &c : v)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    const size_t first = v.find_first_not_of(' ');
    if (first == std::string::npos) return std::string();
    return v.substr(first, v.find_last_not_of(' ') - first + 1);
}

// "Adventure; Platform; Shooter" -> "Adventure": the game list filters by one genre per game.
std::string firstGenre(const std::string &genres) {
    const size_t semicolon = genres.find(';');
    const std::string first = semicolon == std::string::npos ? genres : genres.substr(0, semicolon);
    const size_t end = first.find_last_not_of(' ');
    return end == std::string::npos ? std::string() : first.substr(0, end + 1);
}

}  // namespace

std::string LaunchBoxMetadata::platformFor(const std::string &systemKey) {
    for (const Platform &p : kPlatforms)
        if (strcasecmp(systemKey.c_str(), p.key) == 0) return p.platform;
    return std::string();
}

std::string LaunchBoxMetadata::cacheFile(const std::string &directory, const std::string &systemKey) {
    return directory + "/" + systemKey + ".tsv";
}

std::string LaunchBoxMetadata::namesFile(const std::string &directory, const std::string &systemKey) {
    return directory + "/" + systemKey + ".names.tsv";
}

bool LaunchBoxMetadata::Names::load(const std::string &file) {
    groups_.clear();
    byKey_.clear();
    std::ifstream in(file);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> names;
        size_t from = 0;
        while (true) {
            const size_t tab = line.find('\t', from);
            const std::string name = line.substr(from, tab == std::string::npos ? std::string::npos : tab - from);
            if (!name.empty()) names.push_back(name);
            if (tab == std::string::npos) break;
            from = tab + 1;
        }
        if (names.size() < 2) continue;
        const size_t index = groups_.size();
        for (const std::string &name : names) {
            std::vector<size_t> &list = byKey_[key(name)];
            if (list.empty() || list.back() != index) list.push_back(index);
        }
        groups_.push_back(std::move(names));
    }
    return !groups_.empty();
}

std::vector<std::string> LaunchBoxMetadata::Names::alternatesOf(const std::string &title) const {
    std::vector<std::string> out;
    const std::string k = key(title);
    const auto found = byKey_.find(k);
    if (k.empty() || found == byKey_.end() || found->second.size() != 1) return out;
    for (const std::string &name : groups_[found->second[0]])
        if (key(name) != k) out.push_back(name);
    return out;
}

std::string LaunchBoxMetadata::Names::titleOf(const std::string &title) const {
    const std::string k = key(title);
    const auto found = byKey_.find(k);
    return k.empty() || found == byKey_.end() || found->second.size() != 1 ? std::string() : groups_[found->second[0]].front();
}

// Lower-case letters and digits of the words outside brackets, without the articles: "7th Saga, The (USA)", "The 7th Saga" and
// "7th Saga" are one key, as are "Legend of Zelda, The - A Link to the Past" and "The Legend of Zelda: A Link to the Past".
std::string LaunchBoxMetadata::key(const std::string &title) {
    std::string out, word;
    int depth = 0;
    auto endWord = [&]() {
        if (!word.empty() && word != "the" && word != "a" && word != "an") out += word;
        word.clear();
    };
    for (char c : title) {
        if (c == '(' || c == '[') { endWord(); ++depth; continue; }
        if (c == ')' || c == ']') { endWord(); if (depth) --depth; continue; }
        if (depth) continue;
        if (c >= 'a' && c <= 'z') word += c;
        else if (c >= 'A' && c <= 'Z') word += char(c + 32);
        else if (c >= '0' && c <= '9') word += c;
        else endWord();
    }
    endWord();
    return out;
}

bool LaunchBoxMetadata::load(const std::string &file) {
    byTitle_.clear();
    std::ifstream in(file);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> cells;
        size_t from = 0;
        while (true) {
            const size_t tab = line.find('\t', from);
            if (tab == std::string::npos) { cells.push_back(line.substr(from)); break; }
            cells.push_back(line.substr(from, tab - from));
            from = tab + 1;
        }
        if (cells.size() < 8 || cells[0].empty()) continue;
        GameMeta meta;
        meta.developer = cells[1];
        meta.publisher = cells[2];
        meta.genre = cells[3];
        meta.year = cells[4];
        meta.players = cells[5];
        meta.rating = cells[6];
        meta.ratingVotes = cells[7];
        if (!meta.empty()) byTitle_[cells[0]] = meta;
    }
    return !byTitle_.empty();
}

bool LaunchBoxMetadata::lookup(const std::string &title, GameMeta &out) const {
    const auto found = byTitle_.find(key(title));
    if (found == byTitle_.end()) return false;
    out = found->second;
    return true;
}

// ---- Import

bool LaunchBoxMetadata::Import::begin(const std::string &zipFile, const std::map<std::string, std::vector<std::string>> &wanted) {
    close();
    wanted_ = wanted;
    bySystem_.clear();
    byId_.clear();
    pend_.clear();
    error_.clear();
    ended_ = false;
    seen_ = kept_ = rated_ = systemsWithGames_ = rewritten_ = 0;
    file_ = std::fopen(zipFile.c_str(), "rb");
    if (!file_) { error_ = "cannot open the downloaded archive"; return false; }
    uint64_t offset = 0;
    if (!findEntry(file_, "Metadata.xml", offset, compressedTotal_)) {
        error_ = "the archive has no readable Metadata.xml";
        close();
        return false;
    }
    std::fseek(file_, long(offset), SEEK_SET);
    compressedLeft_ = compressedTotal_;
    z_stream *zs = new z_stream();
    std::memset(zs, 0, sizeof *zs);
    if (inflateInit2(zs, -15) != Z_OK) {
        delete zs;
        error_ = "cannot unpack the archive";
        close();
        return false;
    }
    zs_ = zs;
    in_.assign(64 * 1024, 0);
    return true;
}

void LaunchBoxMetadata::Import::close() {
    if (zs_) {
        inflateEnd(static_cast<z_stream *>(zs_));
        delete static_cast<z_stream *>(zs_);
        zs_ = nullptr;
    }
    if (file_) { std::fclose(file_); file_ = nullptr; }
}

float LaunchBoxMetadata::Import::progress() const {
    if (compressedTotal_ == 0) return 0.0f;
    if (ended_) return 1.0f;
    return float(double(compressedTotal_ - compressedLeft_) / double(compressedTotal_));
}

bool LaunchBoxMetadata::Import::step() {
    if (!zs_ || ended_ || failed()) return false;
    z_stream *zs = static_cast<z_stream *>(zs_);
    static const size_t kBlock = 256 * 1024;
    std::vector<char> out(kBlock);
    zs->next_out = reinterpret_cast<Bytef *>(out.data());
    zs->avail_out = uInt(out.size());
    int rc = Z_OK;
    while (zs->avail_out > 0 && rc == Z_OK) {
        if (zs->avail_in == 0) {
            const size_t want = compressedLeft_ < in_.size() ? size_t(compressedLeft_) : in_.size();
            const size_t got = want ? std::fread(in_.data(), 1, want, file_) : 0;
            if (got == 0) { error_ = "the archive ends too early"; return false; }
            compressedLeft_ -= got;
            zs->next_in = in_.data();
            zs->avail_in = uInt(got);
        }
        rc = inflate(zs, Z_NO_FLUSH);
    }
    if (rc != Z_OK && rc != Z_STREAM_END) { error_ = "the archive is damaged"; return false; }
    feed(out.data(), out.size() - zs->avail_out);
    if (rc == Z_STREAM_END) { ended_ = true; return false; }
    return true;
}

void LaunchBoxMetadata::Import::feed(const char *data, size_t n) {
    pend_.append(data, n);
    size_t pos = 0;
    for (;;) {
        const size_t start = pend_.find("<Game", pos);   // <Game>, <GameAlternateName> and others such as <GameImage>
        if (start == std::string::npos) {
            pos = pend_.size() > 32 ? pend_.size() - 32 : 0;   // a start tag may be cut by the block's end
            break;
        }
        const bool isGame = pend_.compare(start, 6, "<Game>") == 0;
        const bool isAlt = !isGame && pend_.compare(start, 19, "<GameAlternateName>") == 0;
        if (!isGame && !isAlt) {
            if (start + 19 > pend_.size()) { pos = start; break; }   // the tag is not complete yet
            pos = start + 5;
            continue;
        }
        const char *close = isGame ? "</Game>" : "</GameAlternateName>";
        const size_t end = pend_.find(close, start);
        if (end == std::string::npos) { pos = start; break; }
        element(pend_.substr(start, end - start), isGame);
        pos = end + std::strlen(close);
    }
    pend_.erase(0, pos);
}

void LaunchBoxMetadata::Import::add(const std::string &platform, const std::string &title, const Row &row) {
    const auto systems = wanted_.find(platform);
    if (systems == wanted_.end()) return;
    const std::string k = key(title);
    if (k.empty()) return;
    for (const std::string &system : systems->second) {
        std::map<std::string, Row> &rows = bySystem_[system];
        const auto found = rows.find(k);
        if (found == rows.end()) rows.emplace(k, row);
        else if (row.voteCount > found->second.voteCount) found->second = row;   // the entry people voted on most
    }
}

void LaunchBoxMetadata::Import::element(const std::string &block, bool isGame) {
    if (isGame) {
        ++seen_;
        const std::string platform = field(block, "Platform");
        if (wanted_.find(platform) == wanted_.end()) return;
        Row row;
        row.developer = field(block, "Developer");
        row.publisher = field(block, "Publisher");
        row.genre = firstGenre(field(block, "Genres"));
        row.year = field(block, "ReleaseDate").substr(0, 4);
        if (row.year.size() != 4 || row.year.find_first_not_of("0123456789") != std::string::npos || row.year == "0001") row.year.clear();
        const std::string players = field(block, "MaxPlayers");
        row.players = players == "0" ? std::string() : players;
        const double stars = std::atof(field(block, "CommunityRating").c_str());
        const long votes = std::atol(field(block, "CommunityRatingCount").c_str());
        if (stars > 0.0 && votes > 0) {
            char text[16];
            std::snprintf(text, sizeof text, "%.2f", stars);
            row.rating = text;
            row.votes = std::to_string(votes);
            row.voteCount = votes;
            ++rated_;
        }
        const std::string title = field(block, "Name"), id = field(block, "DatabaseID");
        if (title.empty()) return;
        ++kept_;
        add(platform, title, row);
        if (!id.empty()) byId_[id] = Kept{row, platform, {title}};
    } else {
        const auto game = byId_.find(field(block, "DatabaseID"));
        if (game == byId_.end()) return;
        const std::string name = field(block, "AlternateName");
        if (name.empty()) return;
        add(game->second.platform, name, game->second.row);
        // Only names a catalog could hold: the Latin ones (a Japanese script title matches no file name).
        bool latin = true;
        for (unsigned char c : name)
            if (c >= 0xE0) { latin = false; break; }
        std::vector<std::string> &names = game->second.names;
        if (latin && names.size() < 12 && std::find(names.begin(), names.end(), name) == names.end()) names.push_back(name);
    }
}

bool LaunchBoxMetadata::Import::finish(const std::string &directory) {
    systemsWithGames_ = 0;
    rewritten_ = 0;
    bool wrote = true;
    const auto store = [&](const std::string &file, const std::string &text) {
        std::string old;
        {
            std::ifstream in(file, std::ios::binary);
            if (in) { std::ostringstream all; all << in.rdbuf(); old = all.str(); }
        }
        if (old == text) return;   // nothing changed: the card is not written
        if (SafeFileWrite::atomicWrite(file, text)) ++rewritten_;
        else { wrote = false; error_ = "could not write " + file; }
    };
    // The names of the games with more than one, per system; sorted, so a second run writes the same bytes.
    std::map<std::string, std::vector<std::string>> nameLines;
    for (const auto &entry : byId_) {
        const Kept &game = entry.second;
        if (game.names.size() < 2) continue;
        std::string line;
        for (const std::string &name : game.names) {
            if (!line.empty()) line += '\t';
            line += name;
        }
        const auto systems = wanted_.find(game.platform);
        if (systems == wanted_.end()) continue;
        for (const std::string &system : systems->second) nameLines[system].push_back(line);
    }
    for (const auto &system : bySystem_) {
        if (system.second.empty()) continue;
        std::ostringstream text;
        for (const auto &entry : system.second) {
            const Row &r = entry.second;
            text << entry.first << '\t' << r.developer << '\t' << r.publisher << '\t' << r.genre << '\t' << r.year << '\t' << r.players
                 << '\t' << r.rating << '\t' << r.votes << '\n';
        }
        ++systemsWithGames_;
        store(cacheFile(directory, system.first), text.str());
        const auto names = nameLines.find(system.first);
        if (names != nameLines.end()) {
            std::vector<std::string> lines = names->second;
            std::sort(lines.begin(), lines.end());
            std::ostringstream all;
            for (const std::string &line : lines) all << line << '\n';
            store(namesFile(directory, system.first), all.str());
        }
    }
    if (systemsWithGames_ == 0 && error_.empty()) error_ = "none of your systems is in the LaunchBox database";
    close();
    return wrote && systemsWithGames_ > 0;
}
