#include "RommSettings.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <vector>

#include "Paths.h"
#include "SafeFileWrite.h"

namespace RommSettings {
namespace {

const char *const kKeys[] = {"ROMM_URL", "ROMM_TOKEN", "ROMM_USER", "ROMM_PASSWORD"};

bool knownKey(const std::string &key) {
    for (const char *k : kKeys) if (key == k) return true;
    return false;
}

std::string escape(const std::string &value) {
    std::string out;
    for (char c : value) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}

std::string lower(std::string s) {
    for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool endsWith(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// "a.b.c.d" -> four octets; false when it is not a dotted IPv4 address.
bool ipv4(const std::string &host, int octet[4]) {
    int part = 0;
    size_t i = 0;
    while (part < 4) {
        if (i >= host.size() || !std::isdigit(static_cast<unsigned char>(host[i]))) return false;
        int value = 0, digits = 0;
        while (i < host.size() && std::isdigit(static_cast<unsigned char>(host[i]))) {
            value = value * 10 + (host[i] - '0');
            if (++digits > 3 || value > 255) return false;
            ++i;
        }
        octet[part++] = value;
        if (part < 4) {
            if (i >= host.size() || host[i] != '.') return false;
            ++i;
        }
    }
    return i == host.size();
}

}  // namespace

std::string defaultPath() { return MISTER_PAT_ROOT "/romm-settings.ini"; }

bool parseLine(const std::string &rawLine, std::string &key, std::string &value) {
    std::string line = rawLine;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    size_t start = 0;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
    if (start >= line.size() || line[start] == '#' || line[start] == ';') return false;
    const size_t equals = line.find('=', start);
    if (equals == std::string::npos) return false;
    key = line.substr(start, equals - start);
    while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
    std::string rest = line.substr(equals + 1);
    size_t a = 0;
    while (a < rest.size() && (rest[a] == ' ' || rest[a] == '\t')) ++a;
    rest = rest.substr(a);
    value.clear();
    if (!rest.empty() && rest[0] == '"') {
        for (size_t i = 1; i < rest.size(); ++i) {
            if (rest[i] == '\\' && i + 1 < rest.size()) { value += rest[++i]; continue; }
            if (rest[i] == '"') return true;
            value += rest[i];
        }
        return true;   // an unterminated quote keeps what was read
    }
    while (!rest.empty() && (rest.back() == ' ' || rest.back() == '\t')) rest.pop_back();
    value = rest;
    return true;
}

RommCredentials load(const std::string &path) {
    RommCredentials c;
    std::ifstream in(path);
    std::string line, key, value;
    while (std::getline(in, line)) {
        if (!parseLine(line, key, value)) continue;
        if (key == "ROMM_URL") c.url = value;
        else if (key == "ROMM_TOKEN") c.token = value;
        else if (key == "ROMM_USER") c.user = value;
        else if (key == "ROMM_PASSWORD") c.password = value;
    }
    // A file edited by hand may hold an address in another form; one that cannot be used counts as none.
    std::string url, error;
    c.url = normalizeUrl(c.url, url, error) ? url : std::string();
    return c;
}

bool save(const std::string &key, const std::string &value, const std::string &path) {
    if (!knownKey(key)) return false;
    if (value.find_first_of("\r\n") != std::string::npos) return false;

    std::vector<std::string> lines;
    {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
    }
    const std::string replacement = key + "=\"" + escape(value) + "\"";
    bool replaced = false;
    for (std::string &line : lines) {
        std::string k, v;
        if (parseLine(line, k, v) && k == key) { line = replacement; replaced = true; }
    }
    if (lines.empty()) {
        lines.push_back("# Your RomM server. ROMM_TOKEN (a Client API Token) is used when set, else ROMM_USER and ROMM_PASSWORD.");
        lines.push_back("# Not part of the settings backup; readable by anyone who can reach this MiSTer over SSH or FTP.");
        for (const char *k : kKeys) {
            lines.push_back(std::string(k) + "=\"" + (key == k ? escape(value) : std::string()) + "\"");
            if (key == k) replaced = true;
        }
    }
    if (!replaced) lines.push_back(replacement);

    std::ostringstream out;
    for (const std::string &line : lines) out << line << "\n";
    if (!SafeFileWrite::atomicWrite(path, out.str())) return false;
    chmod(path.c_str(), 0600);   // atomicWrite creates 0644; the file holds a secret
    return true;
}

bool privateHost(const std::string &rawHost) {
    const std::string host = lower(rawHost);
    if (host.empty()) return false;
    if (host == "localhost") return true;
    int o[4];
    if (ipv4(host, o)) {
        return o[0] == 10 || o[0] == 127 || (o[0] == 172 && o[1] >= 16 && o[1] <= 31) || (o[0] == 192 && o[1] == 168) ||
               (o[0] == 169 && o[1] == 254) || (o[0] == 100 && o[1] >= 64 && o[1] <= 127);
    }
    if (host.find('.') == std::string::npos) return true;   // "nas", "romm": a name only the home network resolves
    for (const char *suffix : {".local", ".lan", ".home", ".home.arpa", ".internal"})
        if (endsWith(host, suffix)) return true;
    return false;
}

bool normalizeUrl(const std::string &text, std::string &out, std::string &error) {
    out.clear();
    error.clear();
    size_t a = 0, b = text.size();
    while (a < b && std::isspace(static_cast<unsigned char>(text[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1]))) --b;
    std::string rest = text.substr(a, b - a);
    if (rest.empty()) return true;

    std::string scheme;
    const size_t sep = rest.find("://");
    if (sep != std::string::npos) {
        scheme = lower(rest.substr(0, sep));
        rest = rest.substr(sep + 3);
        if (scheme != "http" && scheme != "https") { error = "The address must start with http:// or https://."; return false; }
    }
    // host[:port][/path]
    const size_t slash = rest.find('/');
    std::string authority = slash == std::string::npos ? rest : rest.substr(0, slash);
    std::string path = slash == std::string::npos ? std::string() : rest.substr(slash);
    if (authority.find('@') != std::string::npos) { error = "Enter the user name and password in their own rows, not in the address."; return false; }
    std::string host = authority, port;
    const size_t colon = authority.find(':');
    if (colon != std::string::npos) {
        host = authority.substr(0, colon);
        port = authority.substr(colon + 1);
        if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos || std::atoi(port.c_str()) < 1 ||
            std::atoi(port.c_str()) > 65535) {
            error = "The port after the colon must be a number from 1 to 65535.";
            return false;
        }
    }
    host = lower(host);
    if (host.empty() || host.size() > 253 || host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != std::string::npos ||
        host.front() == '.' || host.front() == '-' || host.back() == '.' || host.back() == '-') {
        error = "The server name may only have letters, digits, dots and dashes.";
        return false;
    }
    if (path.find_first_of("?#") != std::string::npos) { error = "Enter the server's address only, without ? or #."; return false; }
    static const std::string pathChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~/";
    if (path.find_first_not_of(pathChars) != std::string::npos) { error = "The path after the server name has characters that cannot be used."; return false; }
    while (!path.empty() && path.back() == '/') path.pop_back();
    // A copied link into the web interface or the API: the server is what comes before it.
    for (const char *tail : {"/api", "/login"})
        if (endsWith(path, tail)) path.resize(path.size() - std::string(tail).size());

    const bool home = privateHost(host);
    if (scheme.empty()) scheme = home ? "http" : "https";
    if (scheme == "http" && !home) {
        error = "Plain http:// is only allowed for a server on your home network. Use https:// for this address.";
        return false;
    }
    out = scheme + "://" + host + (port.empty() ? std::string() : ":" + port) + path;
    return true;
}

}  // namespace RommSettings
