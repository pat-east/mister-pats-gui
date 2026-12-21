#include "api/ApiMain.h"

#include <cctype>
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
        options.facts = makeMisterFacts();
        options.gui = makeGuiLink(kStateDir);
        options.icons = makeIconSource();
        options.install = makeInstallSource();
        options.ini = makeIniSource();
        options.keys = makeKeyInput();
        options.uploadDir = MISTER_PAT_ROOT "/uploads";
        options.biosCatalog = embeddedBiosCatalog();
        options.biosBackupDir = MISTER_PAT_ROOT "/bios-backup";
        options.backupRoot = MISTER_PAT_ROOT;
        options.backupScript = MISTER_PAT_ROOT "/tools/backup-mister-pat.sh";
        return runService(options);
    } catch (const std::exception &error) {
        std::fprintf(stderr, "api-service: uncaught exception type=%s\n", typeid(error).name());
    } catch (...) {
        std::fprintf(stderr, "api-service: unhandled exception\n");
    }
    return 1;
}

}  // namespace api
