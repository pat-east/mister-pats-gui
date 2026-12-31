#include "api/ApiMain.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>
#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <string>
#include <typeinfo>

#include <unistd.h>

#include "api/ApiService.h"
#include "api/BiosCatalogData.h"
#include "api/IconSource.h"
#include "api/IniSource.h"
#include "api/KeyInput.h"
#include "api/InstallSource.h"
#include "Paths.h"
#include "api/CurationStore.h"
#include "api/LibrarySource.h"
#include "api/DeviceStatus.h"
#include "api/HelpData.h"
#include "api/OpenApiData.h"
#include "api/PlayControl.h"
#include "api/GuiCall.h"
#include "api/MisterFacts.h"
#include "api/PlaylistStore.h"
#include "Version.h"

namespace api {

int typeKeysMain(int argc, char **argv) noexcept {
    try {
        const std::shared_ptr<KeyInput> keys = makeKeyInput();
        if (!keys || !keys->available()) return 2;
        std::vector<KeyStroke> strokes;
        const auto flush = [&]() {
            if (strokes.empty()) return true;
            std::string error;
            const bool ok = keys->send(strokes, error);
            strokes.clear();
            return ok;
        };
        for (int i = 2; i < argc; ++i) {
            const std::string word = argv[i];
            if (word.compare(0, 5, "wait:") == 0) {
                if (!flush()) return 3;
                sleep(unsigned(std::max(0, std::atoi(word.c_str() + 5))));
                continue;
            }
            KeyStroke stroke;
            size_t from = 0;
            while (from <= word.size()) {
                const size_t plus = word.find('+', from);
                const std::string name = word.substr(from, plus == std::string::npos ? std::string::npos : plus - from);
                int code = 0;
                if (!keyCodeOf(name, code)) return 64;
                stroke.codes.push_back(code);
                if (plus == std::string::npos) break;
                from = plus + 1;
            }
            strokes.push_back(stroke);
        }
        return flush() ? 0 : 3;
    } catch (...) {
        return 1;
    }
}

int apiServiceMain(int argc, char **argv) noexcept {
    try {
        ServiceOptions options;
        for (int i = 2; i < argc; ++i) {
            if (!std::strcmp(argv[i], "--config") && i + 1 < argc) options.configFile = argv[++i];
            else if (!std::strcmp(argv[i], "--state-dir") && i + 1 < argc) options.stateDir = argv[++i];
            else { std::fprintf(stderr, "api-service: unknown option %s\n", argv[i]); return 64; }
        }
        options.version = kAppVersion;
        options.openApi = embeddedOpenApi();
        options.help = embeddedHelp();
        char host[128] = "";
        if (gethostname(host, sizeof host - 1) == 0) {
            std::string name(host);
            for (char &c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (!name.empty()) options.hostNames.push_back(name);
        }
        options.status = std::make_shared<DeviceStatus>();
        options.library = makeLibrarySource();
        options.play = std::make_shared<DevicePlay>(kStateDir);
        options.playlists = makePlaylistStore();
        options.curation = makeCurationStore();
        options.facts = makeMisterFacts();
        options.gui = makeGuiLink(kStateDir);
        options.icons = makeIconSource();
        options.achievements = makeAchievementSource();
        options.install = makeInstallSource();
        options.ini = makeIniSource();
        options.keys = makeKeyInput();
        options.uploadDir = MISTER_PAT_ROOT "/uploads";
        options.discCacheDir = MISTER_PAT_ROOT "/disc-cache";
        options.biosCatalog = embeddedBiosCatalog();
        options.biosBackupDir = MISTER_PAT_ROOT "/bios-backup";
        options.backupRoot = MISTER_PAT_ROOT;
        options.backupScript = MISTER_PAT_ROOT "/tools/backup-mister-pat.sh";
        options.backupLists = makeBackupLists();
        return runService(options);
    } catch (const std::exception &error) {
        std::fprintf(stderr, "api-service: uncaught exception type=%s\n", typeid(error).name());
    } catch (...) {
        std::fprintf(stderr, "api-service: unhandled exception\n");
    }
    return 1;
}

}  // namespace api
