# Host build for the portable parts of the renderer. Runs on the development machine, so the
# damage tracking, the navigation maths and the game database can be checked without the MiSTer.

CXX      := c++
BUILDDIR := ../build/tests

# src/device/Version.h includes a header the ARM build generates from release.mk. The host build
# generates the same one next to the tests, so they never depend on a cross-build having run.
include ../release.mk
CONFIG_HEADER := $(BUILDDIR)/gen/ReleaseConfig.h
CXXFLAGS := -std=gnu++14 -O1 -g -Wall -Wextra -I$(BUILDDIR)/gen -I../src/device -I../src/host

$(CONFIG_HEADER): ../release.mk
	@mkdir -p $(dir $@)
	@printf '#pragma once\nconstexpr const char *kReleaseVersion = "$(VERSION)";\nconstexpr const char *kAppVersion = "$(VERSION)";\nconstexpr const char *kDisplayVersion = "$(VERSION)";\nconstexpr unsigned kGamesDbFormat = $(GAMESDB_FORMAT);\nconstexpr const char *kGamesDbHeader = "#mister-pat gamesdb $(GAMESDB_FORMAT)";\n' > $@

DAMAGE   := $(BUILDDIR)/canvas_damage_test
ALPHABET := $(BUILDDIR)/alphabet_test
DISCFOLDERS := $(BUILDDIR)/disc_folders_test
GAMESDB  := $(BUILDDIR)/gamesdb_test
MISTERINI := $(BUILDDIR)/mister_ini_test
GAMEINFO := $(BUILDDIR)/game_info_test
INIEDIT  := $(BUILDDIR)/ini_edit_test
INIGUARD := $(BUILDDIR)/ini_guard_test
CONTROLLERMAP := $(BUILDDIR)/controller_map_test
ARCHIVE  := $(BUILDDIR)/archive_test
LIBVERSIONS := $(BUILDDIR)/library_versions_test
MSUCHEATS := $(BUILDDIR)/msu_cheats_test
MRAFILE  := $(BUILDDIR)/mra_file_test
ARCADESCAN := $(BUILDDIR)/arcade_scan_test
LIBRARYSCAN := $(BUILDDIR)/library_scan_test
CORECHOICE := $(BUILDDIR)/core_choice_test
LIBRETRO := $(BUILDDIR)/libretro_index_test
LRMETA := $(BUILDDIR)/libretro_metadata_test
LBMETA := $(BUILDDIR)/launchbox_metadata_test
RELEASEINFO := $(BUILDDIR)/release_info_test
IMAGECACHE := $(BUILDDIR)/image_cache_worker_test
SSNAMES := $(BUILDDIR)/screenscraper_names_test
SSSTORE := $(BUILDDIR)/screenscraper_store_test
ROMM := $(BUILDDIR)/romm_test
UISOUNDS := $(BUILDDIR)/ui_sounds_test
RAFILES := $(BUILDDIR)/retroachievements_files_test
BOXARTFB := $(BUILDDIR)/boxart_fallback_test
MAINBIN := $(BUILDDIR)/main_binary_test
EXTRACORE := $(BUILDDIR)/extra_core_test
EXTRACHECKS := $(BUILDDIR)/extra_core_checks_test
DIRLOCK := $(BUILDDIR)/direction_lock_test
TRIGGERPROBE := $(BUILDDIR)/trigger_probe_test
KEYTEXT := $(BUILDDIR)/key_text_test
APIKEYFILE := $(BUILDDIR)/api_key_file_test
ATTRACT := $(BUILDDIR)/attract_test
PLAYLISTS := $(BUILDDIR)/playlists_test
KIOSKLOCK := $(BUILDDIR)/kiosk_lock_test
APITEST := $(BUILDDIR)/api_test
APICONTROL := $(BUILDDIR)/api_control_test
APISERVICE := ../src/api/build/api-service
DISCBACKUP := $(BUILDDIR)/disc_backup_test
IMAGE_LIBS := $(shell pkg-config --libs libpng libjpeg)
IMAGE_CFLAGS := $(shell pkg-config --cflags libpng libjpeg)

.DEFAULT_GOAL := all
.PHONY: all run clean

$(DAMAGE) $(ALPHABET) $(GAMESDB) $(MISTERINI) $(CONTROLLERMAP) $(ARCHIVE) $(LIBVERSIONS) $(MSUCHEATS) $(MRAFILE) $(ARCADESCAN) $(LIBRARYSCAN) $(LIBRETRO) $(LRMETA) $(LBMETA) $(RELEASEINFO) $(IMAGECACHE): | $(CONFIG_HEADER)

all: run

$(DAMAGE): canvas_damage_test.cpp ../src/ui-framework/render/soft/Canvas.cpp ../src/ui-framework/render/soft/Canvas.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -I../src canvas_damage_test.cpp ../src/ui-framework/render/soft/Canvas.cpp -o $@

$(DISCFOLDERS): disc_folders_test.cpp ../src/device/DiscFolders.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) disc_folders_test.cpp -o $@

$(ALPHABET): alphabet_test.cpp ../src/device/Alphabet.cpp ../src/device/Alphabet.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) alphabet_test.cpp ../src/device/Alphabet.cpp -o $@

$(GAMESDB): gamesdb_test.cpp ../src/device/GameDatabase.cpp ../src/device/SystemCatalog.cpp ../src/device/CoreIndex.cpp \
            ../src/device/Library.cpp ../src/device/DebugLog.cpp ../src/device/MraFile.cpp ../src/device/Archive.cpp \
            ../src/device/SafeFileWrite.cpp ../src/device/ArcadeGroups.h ../src/device/GameDatabase.h ../src/device/SystemCatalog.h ../src/device/CoreIndex.h ../src/device/Library.h ../src/device/Paths.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) gamesdb_test.cpp ../src/device/GameDatabase.cpp ../src/device/SystemCatalog.cpp \
	    ../src/device/CoreIndex.cpp ../src/device/Library.cpp ../src/device/CoreAssociations.cpp ../src/device/DebugLog.cpp ../src/device/MraFile.cpp ../src/device/Archive.cpp \
	    ../src/device/SafeFileWrite.cpp -o $@

$(LIBVERSIONS): library_versions_test.cpp ../src/device/Library.cpp ../src/device/Library.h ../src/device/VersionChoice.cpp ../src/device/VersionChoice.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) library_versions_test.cpp ../src/device/Library.cpp ../src/device/CoreAssociations.cpp ../src/device/DebugLog.cpp ../src/device/MraFile.cpp ../src/device/Archive.cpp ../src/device/SystemCatalog.cpp ../src/device/CoreIndex.cpp ../src/device/GameDatabase.cpp ../src/device/SafeFileWrite.cpp ../src/device/VersionChoice.cpp -o $@

$(GAMEINFO): game_info_test.cpp ../src/device/GameInfoStore.cpp ../src/device/GameInfoStore.h ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp \
             ../src/device/ScreenScraperNames.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) game_info_test.cpp ../src/device/GameInfoStore.cpp ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp \
	    ../src/device/ScreenScraperNames.cpp -o $@

$(ROMM): romm_test.cpp ../src/device/RommSettings.cpp ../src/device/RommSettings.h ../src/device/RommIndex.cpp ../src/device/RommIndex.h \
         ../src/device/GameFacts.h ../src/device/GameInfoStore.cpp ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp ../src/device/ScreenScraperNames.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) romm_test.cpp ../src/device/RommSettings.cpp ../src/device/RommIndex.cpp ../src/device/GameInfoStore.cpp \
	    ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp ../src/device/ScreenScraperNames.cpp -o $@

$(MISTERINI): mister_ini_test.cpp ../src/device/MisterIni.cpp ../src/device/IniEdit.cpp ../src/device/SafeFileWrite.cpp \
              ../src/device/MisterIni.h ../src/device/SafeFileWrite.h ../src/device/Paths.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) mister_ini_test.cpp ../src/device/MisterIni.cpp ../src/device/IniEdit.cpp ../src/device/SafeFileWrite.cpp -o $@

$(INIEDIT): ini_edit_test.cpp ../src/device/IniEdit.cpp ../src/device/IniEdit.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) ini_edit_test.cpp ../src/device/IniEdit.cpp -o $@

$(INIGUARD): ini_guard_test.cpp ../src/device/IniGuard.cpp ../src/device/IniGuard.h ../src/device/SafeFileWrite.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) ini_guard_test.cpp ../src/device/IniGuard.cpp ../src/device/SafeFileWrite.cpp -o $@

$(CONTROLLERMAP): controller_map_test.cpp ../src/device/ControllerMap.cpp ../src/device/SafeFileWrite.cpp \
                  ../src/device/ControllerMap.h ../src/device/ControllerId.h ../src/device/SafeFileWrite.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) controller_map_test.cpp ../src/device/ControllerMap.cpp ../src/device/SafeFileWrite.cpp -o $@

$(ARCHIVE): archive_test.cpp ../src/device/Archive.cpp ../src/device/Archive.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) archive_test.cpp ../src/device/Archive.cpp -o $@

$(MSUCHEATS): msu_cheats_test.cpp ../src/device/MsuCheats.cpp ../src/device/MsuCheats.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) msu_cheats_test.cpp ../src/device/MsuCheats.cpp -o $@

$(MRAFILE): mra_file_test.cpp ../src/device/MraFile.cpp ../src/device/Archive.cpp ../src/device/MraFile.h ../src/device/Archive.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) mra_file_test.cpp ../src/device/MraFile.cpp ../src/device/Archive.cpp -o $@

$(ARCADESCAN): arcade_scan_test.cpp ../src/device/LibraryScan.cpp ../src/device/ArcadeScan.cpp ../src/device/ArcadeCheckCache.cpp ../src/device/MraFile.cpp \
               ../src/device/Archive.cpp ../src/device/GameDatabase.cpp ../src/device/SafeFileWrite.cpp \
               ../src/device/SystemCatalog.cpp ../src/device/CoreIndex.cpp ../src/device/DebugLog.cpp ../src/device/ArcadeGroups.h \
               ../src/device/LibraryScan.h ../src/device/GameDatabase.h ../src/device/SystemCatalog.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) arcade_scan_test.cpp ../src/device/LibraryScan.cpp ../src/device/ArcadeScan.cpp ../src/device/ArcadeCheckCache.cpp \
	    ../src/device/MraFile.cpp ../src/device/Archive.cpp ../src/device/GameDatabase.cpp ../src/device/SafeFileWrite.cpp \
	    ../src/device/SystemCatalog.cpp ../src/device/CoreIndex.cpp ../src/device/DebugLog.cpp -o $@

$(CORECHOICE): core_choice_test.cpp ../src/device/CoreIndex.cpp ../src/device/CoreIndex.h ../src/device/CoreAssociations.cpp ../src/device/CoreAssociations.h ../src/device/SafeFileWrite.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) core_choice_test.cpp ../src/device/CoreIndex.cpp ../src/device/CoreAssociations.cpp ../src/device/SafeFileWrite.cpp -o $@

$(LIBRARYSCAN): library_scan_test.cpp ../src/device/LibraryScan.cpp ../src/device/ArcadeScan.cpp ../src/device/ArcadeCheckCache.cpp ../src/device/MraFile.cpp \
                ../src/device/Archive.cpp ../src/device/GameDatabase.cpp ../src/device/SafeFileWrite.cpp \
                ../src/device/SystemCatalog.cpp ../src/device/CoreIndex.cpp ../src/device/DebugLog.cpp ../src/device/Library.cpp ../src/device/Launcher.cpp \
                ../src/device/LibraryScan.h ../src/device/DiscFolders.h ../src/device/GameDatabase.h ../src/device/SystemCatalog.h ../src/device/Library.h ../src/device/Launcher.h ../src/device/Archive.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) library_scan_test.cpp ../src/device/LibraryScan.cpp ../src/device/ArcadeScan.cpp ../src/device/ArcadeCheckCache.cpp \
	    ../src/device/MraFile.cpp ../src/device/Archive.cpp ../src/device/GameDatabase.cpp ../src/device/SafeFileWrite.cpp \
	    ../src/device/SystemCatalog.cpp ../src/device/CoreIndex.cpp ../src/device/DebugLog.cpp ../src/device/Library.cpp ../src/device/CoreAssociations.cpp ../src/device/Launcher.cpp -o $@

$(LIBRETRO): libretro_index_test.cpp ../src/device/LibretroIndex.cpp ../src/device/Downloader.cpp \
             ../src/device/LibretroIndex.h ../src/device/Downloader.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) libretro_index_test.cpp ../src/device/LibretroIndex.cpp ../src/device/Downloader.cpp ../src/device/DebugLog.cpp -o $@

$(LBMETA): launchbox_metadata_test.cpp ../src/device/LaunchBoxMetadata.cpp ../src/device/LaunchBoxMetadata.h ../src/device/GameMeta.h \
           ../src/device/SafeFileWrite.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) launchbox_metadata_test.cpp ../src/device/LaunchBoxMetadata.cpp ../src/device/SafeFileWrite.cpp -lz -o $@

$(LRMETA): libretro_metadata_test.cpp ../src/device/LibretroMetadata.cpp ../src/device/LibretroMetadata.h ../src/device/LibretroIndex.cpp \
           ../src/device/Downloader.cpp ../src/device/SafeFileWrite.cpp ../src/device/DebugLog.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) libretro_metadata_test.cpp ../src/device/LibretroMetadata.cpp ../src/device/LibretroIndex.cpp \
	    ../src/device/Downloader.cpp ../src/device/SafeFileWrite.cpp ../src/device/DebugLog.cpp -o $@

$(RELEASEINFO): release_info_test.cpp ../src/device/ReleaseInfo.cpp ../src/device/ReleaseInfo.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) release_info_test.cpp ../src/device/ReleaseInfo.cpp -o $@

$(IMAGECACHE): image_cache_worker_test.cpp ../src/device/ImageCache.cpp ../src/device/Image.cpp \
               ../src/device/ArtworkIndex.cpp ../src/device/DebugLog.cpp ../src/device/SafeFileWrite.cpp \
               ../src/device/ImageCache.h ../src/device/Image.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) $(IMAGE_CFLAGS) -I../src/device -I../src/host image_cache_worker_test.cpp \
	    ../src/device/ImageCache.cpp ../src/device/Image.cpp ../src/device/ArtworkIndex.cpp \
	    ../src/device/DebugLog.cpp ../src/device/SafeFileWrite.cpp $(IMAGE_LIBS) -o $@

$(SSNAMES): screenscraper_names_test.cpp ../src/device/ScreenScraperNames.cpp ../src/device/ScreenScraperNames.h \
            ../src/device/MiniJson.cpp ../src/device/MiniJson.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) screenscraper_names_test.cpp ../src/device/ScreenScraperNames.cpp ../src/device/MiniJson.cpp -o $@

$(SSSTORE): screenscraper_store_test.cpp ../src/device/ScreenScraperCache.cpp ../src/device/ScreenScraperCache.h \
            ../src/device/ScreenScraperNames.cpp ../src/device/ScreenScraperSettings.cpp ../src/device/ScreenScraperSettings.h \
            ../src/device/SafeFileWrite.cpp ScreenScraperDevLoginStub.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) screenscraper_store_test.cpp ../src/device/ScreenScraperCache.cpp ../src/device/ScreenScraperNames.cpp \
		../src/device/ScreenScraperSettings.cpp ../src/device/SafeFileWrite.cpp ScreenScraperDevLoginStub.cpp -o $@

$(BOXARTFB): boxart_fallback_test.cpp ../src/device/BoxartMisses.cpp ../src/device/BoxartMisses.h ../src/device/TheGamesDbBoxart.cpp ../src/device/TheGamesDbBoxart.h \
             ../src/device/ScreenScraperNames.cpp ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp ../src/device/Downloader.cpp ../src/device/DebugLog.cpp \
             ../src/device/TheGamesDbPlatforms.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -I../src/device boxart_fallback_test.cpp ../src/device/BoxartMisses.cpp ../src/device/TheGamesDbBoxart.cpp ../src/device/ScreenScraperNames.cpp \
	    ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp ../src/device/Downloader.cpp ../src/device/DebugLog.cpp ../src/device/TheGamesDbPlatforms.cpp -o $@

$(RAFILES): retroachievements_files_test.cpp ../src/host/bridge/settings/RaFiles.cpp ../src/host/bridge/settings/RaFiles.h \
            ../src/host/bridge/settings/RaHttp.cpp ../src/host/bridge/settings/RaHttp.h ../src/device/SafeFileWrite.cpp ../src/device/Downloader.cpp ../src/device/DebugLog.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -I../src -I../src/device -I../src/host -I../src/host/bridge retroachievements_files_test.cpp ../src/host/bridge/settings/RaFiles.cpp \
	    ../src/host/bridge/settings/RaHttp.cpp ../src/host/bridge/settings/RaProfile.cpp ../src/host/bridge/settings/RaGameHash.cpp ../src/device/MiniJson.cpp ../src/device/SafeFileWrite.cpp ../src/device/Downloader.cpp ../src/device/DebugLog.cpp -lz -o $@

$(MAINBIN): main_binary_test.cpp ../src/device/MainBinary.cpp ../src/device/MainBinary.h ../src/device/UpdateFiles.cpp ../src/device/ReleaseInfo.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -Dst_mtim=st_mtimespec -Dst_ctim=st_ctimespec -I../src/device -I../src/host main_binary_test.cpp ../src/device/MainBinary.cpp ../src/device/UpdateFiles.cpp ../src/device/ReleaseInfo.cpp \
	    ../src/device/Downloader.cpp ../src/device/VerifiedDownloader.cpp ../src/device/DebugLog.cpp ../src/device/SafeFileWrite.cpp -o $@

$(UISOUNDS): ui_sounds_test.cpp ../src/host/UiSounds.cpp ../src/host/UiSounds.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -pthread -I../src/device -I../src/host ui_sounds_test.cpp ../src/host/UiSounds.cpp -o $@

$(EXTRACORE): extra_core_test.cpp ../src/device/ExtraCoreCatalog.cpp ../src/device/ExtraCoreCatalog.h ../src/device/ExtraCoreData.h ../src/device/ExtraCoreInstaller.cpp ../src/device/ExtraCoreInstaller.h ../src/device/MiniJson.cpp ../src/device/Downloader.cpp ../src/device/UpdateFiles.cpp ../src/device/ReleaseInfo.cpp ../src/device/SafeFileWrite.cpp ../src/device/VerifiedDownloader.cpp ../src/device/DebugLog.cpp
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -pthread -Dst_mtim=st_mtimespec -Dst_ctim=st_ctimespec extra_core_test.cpp ../src/device/ExtraCoreCatalog.cpp ../src/device/ExtraCoreInstaller.cpp ../src/device/MiniJson.cpp ../src/device/Downloader.cpp ../src/device/UpdateFiles.cpp ../src/device/ReleaseInfo.cpp ../src/device/SafeFileWrite.cpp ../src/device/VerifiedDownloader.cpp ../src/device/DebugLog.cpp -o $@

$(EXTRACHECKS): extra_core_checks_test.cpp ../src/device/ExtraCoreChecks.cpp ../src/device/ExtraCoreChecks.h ../src/device/MraFile.cpp ../src/device/Archive.cpp ../src/device/MraFile.h ../src/device/Archive.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) extra_core_checks_test.cpp ../src/device/ExtraCoreChecks.cpp ../src/device/MraFile.cpp ../src/device/Archive.cpp -o $@

$(DIRLOCK): direction_lock_test.cpp ../src/host/DirectionLock.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) direction_lock_test.cpp -o $@

$(TRIGGERPROBE): trigger_probe_test.cpp ../src/host/TriggerProbe.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) trigger_probe_test.cpp -o $@

$(APIKEYFILE): api_key_file_test.cpp ../src/device/ApiKeyFile.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) api_key_file_test.cpp -o $@

$(KEYTEXT): key_text_test.cpp ../src/host/KeyText.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) key_text_test.cpp -o $@

ATTRACT_SOURCES := ../src/host/attract/AttractInput.cpp ../src/host/attract/AttractQueue.cpp ../src/host/attract/AttractRunner.cpp

$(ATTRACT): attract_test.cpp $(ATTRACT_SOURCES) $(wildcard ../src/host/attract/*.h)
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) attract_test.cpp $(ATTRACT_SOURCES) -o $@

$(KIOSKLOCK): kiosk_lock_test.cpp ../src/device/KioskLock.cpp ../src/device/KioskLock.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) kiosk_lock_test.cpp ../src/device/KioskLock.cpp -o $@

API_SOURCES := $(filter-out ../src/api/ApiServer.cpp ../src/api/ApiService.cpp ../src/api/ApiMain.cpp ../src/api/OpenApiData.cpp ../src/api/HelpData.cpp ../src/api/DeviceLibrary.cpp ../src/api/DevicePlaylists.cpp ../src/api/DeviceFacts.cpp ../src/api/DeviceIcons.cpp ../src/api/DeviceInstall.cpp ../src/api/DeviceIni.cpp ../src/api/DeviceKeys.cpp,$(wildcard ../src/api/*.cpp)) ../src/app/settings/mister/IniCatalog.cpp ../src/device/IniEdit.cpp ../src/device/MisterIni.cpp ../src/device/IniGuard.cpp ../src/device/SafeFileWrite.cpp ../src/device/KioskLock.cpp ../src/device/GameSearch.cpp ../src/device/MiniJson.cpp

$(APITEST): api_test.cpp $(API_SOURCES) $(wildcard ../src/api/*.h) | $(CONFIG_HEADER)
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -I../src api_test.cpp $(API_SOURCES) -o $@

$(APISERVICE): $(wildcard ../src/api/*.cpp ../src/api/*.h ../src/api/host/*.cpp) ../docs/openapi.yaml
	$(MAKE) -C ../src/api

$(APICONTROL): api_control_test.cpp ../src/api/ApiControl.cpp ../src/api/ApiConfig.cpp ../src/api/ApiToken.cpp $(wildcard ../src/api/*.h) $(APISERVICE)
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) -I../src -DSERVICE_BINARY='"$(abspath $(APISERVICE))"' -pthread api_control_test.cpp ../src/api/ApiControl.cpp ../src/api/ApiConfig.cpp ../src/api/ApiToken.cpp -o $@

$(PLAYLISTS): playlists_test.cpp ../src/device/Playlists.cpp ../src/device/Playlists.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) playlists_test.cpp ../src/device/Playlists.cpp -o $@

$(DISCBACKUP): disc_backup_test.cpp ../src/device/DiscBackup.cpp ../src/device/DiscBackup.h
	@mkdir -p $(BUILDDIR)
	$(CXX) $(CXXFLAGS) disc_backup_test.cpp ../src/device/DiscBackup.cpp -o $@

run: $(APITEST) $(APICONTROL) $(PLAYLISTS) $(DISCBACKUP) $(KIOSKLOCK) $(ATTRACT) $(TRIGGERPROBE) $(KEYTEXT) $(APIKEYFILE) $(DIRLOCK) $(EXTRACHECKS) $(EXTRACORE) $(MAINBIN) $(RAFILES) $(BOXARTFB) $(UISOUNDS) $(DAMAGE) $(ALPHABET) $(DISCFOLDERS) $(GAMESDB) $(MISTERINI) $(GAMEINFO) $(INIEDIT) $(INIGUARD) $(CONTROLLERMAP) $(ARCHIVE) $(LIBVERSIONS) $(MSUCHEATS) $(MRAFILE) $(ARCADESCAN) $(LIBRARYSCAN) $(CORECHOICE) $(LIBRETRO) $(LRMETA) $(LBMETA) $(RELEASEINFO) $(IMAGECACHE) $(SSNAMES) $(SSSTORE) $(ROMM)
	@$(APITEST)
	@echo
	@$(APICONTROL)
	@echo
	@$(PLAYLISTS)
	@echo
	@$(DISCBACKUP)
	@echo
	@$(KIOSKLOCK)
	@echo
	@$(ATTRACT)
	@echo
	@$(TRIGGERPROBE)
	@$(KEYTEXT)
	@$(APIKEYFILE)
	@echo
	@$(DIRLOCK)
	@echo
	@$(EXTRACHECKS)
	@echo
	@$(EXTRACORE)
	@$(MAINBIN)
	@echo
	@$(DAMAGE)
	@echo
	@$(ALPHABET)
	@echo
	@$(DISCFOLDERS)
	@echo
	@$(GAMESDB)
	@echo
	@$(MISTERINI)
	@echo
	@$(GAMEINFO)
	@echo
	@$(INIEDIT)
	@$(INIGUARD)
	@echo
	@$(CONTROLLERMAP)
	@echo
	@$(ARCHIVE)
	@$(MSUCHEATS)
	@$(LIBVERSIONS)
	@echo
	@$(MRAFILE)
	@echo
	@$(ARCADESCAN)
	@echo
	@$(LIBRARYSCAN)
	@echo
	@$(CORECHOICE)
	@echo
	@$(LIBRETRO)
	@echo
	@$(LRMETA)
	@$(LBMETA)
	@echo
	@$(RELEASEINFO)
	@echo
	@$(IMAGECACHE)
	@echo
	@$(SSNAMES)
	@echo
	@$(SSSTORE)
	@echo
	@$(ROMM)
	@$(UISOUNDS)

clean:
	rm -rf $(BUILDDIR)
