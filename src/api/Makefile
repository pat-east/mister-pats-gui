# Host build of the API service (docs/API.md): runs on the development machine, so the service can be tried with curl without a MiSTer.
#   make -C src/api            build/api-service
#   make -C src/api run        a service on port 8080 with a throw-away config in build/run (token printed)
# The device build compiles src/api/*.cpp into the library (the root Makefile); src/api/host stays out of it.

CXX      := c++
BUILD    := build
include ../../release.mk
GEN      := $(BUILD)/gen
CXXFLAGS := -std=gnu++14 -O1 -g -Wall -Wextra -pthread -I.. -I../device -I../../third_party/httplib -I$(GEN)

SOURCES  := $(filter-out DeviceCuration.cpp DeviceLibrary.cpp DevicePlaylists.cpp DeviceFacts.cpp DeviceIcons.cpp DeviceInstall.cpp DeviceIni.cpp DeviceKeys.cpp DeviceAchievements.cpp,$(wildcard *.cpp)) ../app/settings/mister/IniCatalog.cpp ../device/IniEdit.cpp ../device/MisterIni.cpp ../device/IniGuard.cpp ../device/SafeFileWrite.cpp ../device/DebugLog.cpp ../device/KioskLock.cpp ../device/GameSearch.cpp ../device/MiniJson.cpp ../app/SystemNames.cpp
OBJECTS  := $(patsubst %.cpp,$(BUILD)/%.o,$(notdir $(SOURCES))) $(BUILD)/OpenApiData.o $(BUILD)/HelpData.o $(BUILD)/BiosCatalogData.o $(BUILD)/host_Main.o
VPATH    := . ../device ../app/settings/mister ../app host

.PHONY: all run clean
all: $(BUILD)/api-service

$(GEN)/ReleaseConfig.h: ../../release.mk
	@mkdir -p $(GEN)
	@printf '#pragma once\nconstexpr const char *kReleaseVersion = "$(VERSION)";\nconstexpr const char *kAppVersion = "$(VERSION)";\nconstexpr const char *kDisplayVersion = "$(VERSION)";\nconstexpr unsigned kGamesDbFormat = $(GAMESDB_FORMAT);\nconstexpr const char *kGamesDbHeader = "#mister-pat gamesdb $(GAMESDB_FORMAT)";\n' > $@

$(GEN)/OpenApiData.cpp: ../../docs/openapi.yaml ../../tools/dev/embed-openapi.py
	@mkdir -p $(GEN)
	python3 ../../tools/dev/embed-openapi.py ../../docs/openapi.yaml $@

$(GEN)/BiosCatalogData.cpp: ../../assets/bios-catalog.tsv ../../tools/dev/embed-bios-catalog.py
	@mkdir -p $(GEN)
	python3 ../../tools/dev/embed-bios-catalog.py ../../assets/bios-catalog.tsv $@

$(BUILD)/BiosCatalogData.o: $(GEN)/BiosCatalogData.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(GEN)/HelpData.cpp: $(wildcard ../../docs/help/*.md) ../../tools/dev/embed-help.py
	@mkdir -p $(GEN)
	python3 ../../tools/dev/embed-help.py ../../docs/help $@

$(BUILD)/HelpData.o: $(GEN)/HelpData.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/OpenApiData.o: $(GEN)/OpenApiData.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/host_Main.o: host/Main.cpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/%.o: %.cpp $(GEN)/ReleaseConfig.h
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/api-service: $(OBJECTS)
	$(CXX) $(OBJECTS) -pthread -o $@

run: $(BUILD)/api-service
	@mkdir -p $(BUILD)/run
	@printf 'token=K7M29QXA\nport=8080\ncontrol=0\nmanage=0\nmcp=1\n' > $(BUILD)/run/api.txt
	@echo "token K7M29QXA, try: curl -H 'Authorization: Bearer K7M29QXA' http://127.0.0.1:8080/api/v1/status"
	$(BUILD)/api-service --api-service --config $(BUILD)/run/api.txt --state-dir $(BUILD)/run/state

clean:
	rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
