# Cross-build for the MiSTer ARM target. The small loader stays at the configured gui= path;
# the C++ GUI is a versioned shared library; an optional relative symlink pins a version.
include release.mk

# Compile in parallel: one job per core (JOBS=4 make to choose). Without this make compiles one file at a time.
JOBS ?= $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 2)
MAKEFLAGS += -j$(JOBS)

CROSS   ?= arm-unknown-linux-gnueabihf
CC      := $(CROSS)-gcc
CXX     := $(CROSS)-g++
STRIP   := $(CROSS)-strip
OBJCOPY := $(CROSS)-objcopy

SYSROOT := third_party/sysroot
FLAVOR := release
OUT := build
# kAppVersion (= VERSION) must stay plain X.Y.Z: updates compare it and the loader reads library file names. A
# development build may show another text (make DISPLAY_VERSION=0.9.0-dev) through kDisplayVersion only.
DISPLAY_VERSION := $(VERSION)

CONFIG_DIR := build/$(FLAVOR)
CONFIG_HEADER := $(CONFIG_DIR)/ReleaseConfig.h
LOADER := $(OUT)/mister-gui
LIBRARY := $(OUT)/mister-pats-gui-$(VERSION).so
LOADER_OBJ := build/obj/$(FLAVOR)/host/Loader.o
# Source layout (src/README.md): src/device (the services), src/host (the process, display, input and the bridge that
# connects the new GUI to the services), src/ui-framework, src/app. Object files mirror the source tree below
# build/obj/$(FLAVOR)/.
APP_SOURCES := $(wildcard src/api/*.cpp src/device/*.cpp src/device/db/*.cpp src/host/*.cpp src/host/attract/*.cpp src/host/bridge/*.cpp src/host/bridge/settings/*.cpp)
APP_OBJECTS := $(patsubst src/%.cpp,build/obj/$(FLAVOR)/%.o,$(APP_SOURCES))
# The UI framework (src/ui-framework) and the new GUI (src/app) are compiled into the library; the
# framework's host runner and PNG presenter (demo/main.cpp, platform/host) and src/app/host stay out.
UI_SOURCES := $(wildcard src/ui-framework/core/*.cpp src/ui-framework/render/soft/*.cpp src/ui-framework/kit/*.cpp src/app/*.cpp src/app/settings/*.cpp src/app/settings/*/*.cpp) $(filter-out src/ui-framework/demo/main.cpp,$(wildcard src/ui-framework/demo/*.cpp))
UI_OBJECTS := $(patsubst src/%.cpp,build/obj/$(FLAVOR)/%.o,$(UI_SOURCES))
APP_OBJECTS += $(UI_OBJECTS)
ICON_DATA_CPP := build/$(FLAVOR)/IconData.cpp
ICON_DATA_OBJ := build/obj/$(FLAVOR)/IconData.o
APP_OBJECTS += $(ICON_DATA_OBJ)
EMBED_INDEX_CPP := build/$(FLAVOR)/DiscIndexData.cpp
EMBED_INDEX_OBJ := build/obj/$(FLAVOR)/DiscIndexData.o
APP_OBJECTS += $(EMBED_INDEX_OBJ)
# The API service (src/api): the contract it serves is docs/openapi.yaml as built in (tools/dev/embed-openapi.py).
OPENAPI_CPP := build/$(FLAVOR)/OpenApiData.cpp
OPENAPI_OBJ := build/obj/$(FLAVOR)/OpenApiData.o
APP_OBJECTS += $(OPENAPI_OBJ)
BIOS_CPP := build/$(FLAVOR)/BiosCatalogData.cpp
BIOS_OBJ := build/obj/$(FLAVOR)/BiosCatalogData.o
APP_OBJECTS += $(BIOS_OBJ)
HELP_CPP := build/$(FLAVOR)/HelpData.cpp
HELP_OBJ := build/obj/$(FLAVOR)/HelpData.o
APP_OBJECTS += $(HELP_OBJ)
DEV_LOGIN_ENV := $(firstword $(wildcard _build/screenscraper.env .screenscraper.fr.env) _build/screenscraper.env)
DEV_LOGIN_CPP := build/$(FLAVOR)/ScreenScraperDevLogin.cpp
DEV_LOGIN_OBJ := build/obj/$(FLAVOR)/ScreenScraperDevLogin.o
APP_OBJECTS += $(DEV_LOGIN_OBJ)
# SQLite, pinned in third_party/sqlite/ (sqlite.pin); only src/device/db/ includes its header.
SQLITE_FLAGS := -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_DEPRECATED -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DQS=0
SQLITE_OBJ := build/obj/$(FLAVOR)/third_party/sqlite3.o
APP_OBJECTS += $(SQLITE_OBJ)
DEPS := $(APP_OBJECTS:.o=.d) $(LOADER_OBJ:.o=.d)
BUILD_CONFIG := $(CONFIG_DIR)/.build-config

ARCH_FLAGS := -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb
# Large files: without this the 32 bit build cannot even stat a file over 2 GB (large MSU-1 zips, disc images).
COMMON_FLAGS := -O2 -g -fno-omit-frame-pointer -Wall -Wextra -D_FILE_OFFSET_BITS=64 $(ARCH_FLAGS)
CXXFLAGS := -std=gnu++14 $(COMMON_FLAGS) -fPIC -fvisibility=hidden -pthread \
            -I$(CONFIG_DIR) -Isrc -Isrc/device -Isrc/host -Ithird_party/httplib -Ithird_party/sqlite -Wno-psabi -I$(SYSROOT)/include -I$(SYSROOT)/include/freetype2
CFLAGS := -std=c11 $(COMMON_FLAGS) -Isrc/device -Isrc/host
LIBRARY_LDFLAGS := -shared -static-libstdc++ -static-libgcc -Wl,--build-id=sha1 \
                   -Wl,--no-undefined -Wl,--wrap=__cxa_throw -L$(SYSROOT)/lib
LIBRARY_LIBS := -lfreetype -lpng16 -ljpeg -lavformat -lavcodec -lswscale -lswresample -lavutil -lz -lm -pthread
LOADER_LDFLAGS := -Wl,--build-id=sha1 -ldl

DEVICE ?= root@192.168.64.191
REMOTE ?= /media/fat/mister-pat

.PHONY: all clean deps deploy run poc-video poc-saverbench package-release FORCE

all: $(LOADER) $(LIBRARY)

FORCE:

$(CONFIG_HEADER): release.mk Makefile
	@mkdir -p $(dir $@)
	@printf '#pragma once\nconstexpr const char *kReleaseVersion = "$(VERSION)";\nconstexpr const char *kAppVersion = "$(VERSION)";\nconstexpr const char *kDisplayVersion = "$(DISPLAY_VERSION)";\nconstexpr unsigned kGamesDbFormat = $(GAMESDB_FORMAT);\nconstexpr const char *kGamesDbHeader = "#mister-pat gamesdb $(GAMESDB_FORMAT)";\n' > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv $@.tmp $@

$(BUILD_CONFIG): FORCE
	@mkdir -p $(dir $@)
	@printf '%s\n' '$(CXXFLAGS)' '$(CFLAGS)' '$(LIBRARY_LDFLAGS)' '$(LIBRARY_LIBS)' > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv $@.tmp $@

$(APP_OBJECTS): $(CONFIG_HEADER) $(BUILD_CONFIG)
$(LOADER_OBJ): $(BUILD_CONFIG)

$(EMBED_INDEX_CPP): assets/disc-index.tsv tools/dev/embed-disc-index.py
	@mkdir -p $(dir $@)
	python3 tools/dev/embed-disc-index.py assets/disc-index.tsv $@

$(OPENAPI_CPP): docs/openapi.yaml tools/dev/embed-openapi.py
	@mkdir -p $(dir $@)
	python3 tools/dev/embed-openapi.py docs/openapi.yaml $@

$(OPENAPI_OBJ): $(OPENAPI_CPP) $(CONFIG_HEADER) $(BUILD_CONFIG)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $(OPENAPI_CPP) -o $@

# The BIOS catalog (assets/bios-catalog.tsv) is linked in too: an update replaces the binary only.
$(BIOS_CPP): assets/bios-catalog.tsv tools/dev/embed-bios-catalog.py
	@mkdir -p $(dir $@)
	python3 tools/dev/embed-bios-catalog.py assets/bios-catalog.tsv $@

$(BIOS_OBJ): $(BIOS_CPP) $(CONFIG_HEADER) $(BUILD_CONFIG)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $(BIOS_CPP) -o $@

# The help guides (docs/help/*.md) the API serves, built in the same way.
$(HELP_CPP): $(wildcard docs/help/*.md) tools/dev/embed-help.py
	@mkdir -p $(dir $@)
	python3 tools/dev/embed-help.py docs/help $@

$(HELP_OBJ): $(HELP_CPP) $(CONFIG_HEADER) $(BUILD_CONFIG)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $(HELP_CPP) -o $@

# The UI framework's icon set: Bootstrap Icons as SVG, embedded at build time (src/ui-framework/tools/embed-icons.py).
$(ICON_DATA_CPP): $(wildcard src/ui-framework/assets/bootstrap-icons/*.svg) src/ui-framework/tools/embed-icons.py
	@mkdir -p $(dir $@)
	python3 src/ui-framework/tools/embed-icons.py src/ui-framework/assets/bootstrap-icons $@

$(ICON_DATA_OBJ): $(ICON_DATA_CPP) $(CONFIG_HEADER) $(BUILD_CONFIG)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $(ICON_DATA_CPP) -o $@

$(EMBED_INDEX_OBJ): $(EMBED_INDEX_CPP) src/device/DiscIndexData.h $(CONFIG_HEADER) $(BUILD_CONFIG)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $(EMBED_INDEX_CPP) -o $@

# The developer login comes from the git-ignored $(DEV_LOGIN_ENV), scrambled; without it the
# build has no login. FORCE-free on purpose: the file is rebuilt when the env file changes.
$(DEV_LOGIN_CPP): $(wildcard $(DEV_LOGIN_ENV)) tools/dev/embed-dev-login.py
	@mkdir -p $(dir $@)
	python3 tools/dev/embed-dev-login.py $(DEV_LOGIN_ENV) $@

$(DEV_LOGIN_OBJ): $(DEV_LOGIN_CPP) src/device/ScreenScraperDevLogin.h $(CONFIG_HEADER) $(BUILD_CONFIG)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $(DEV_LOGIN_CPP) -o $@

$(SQLITE_OBJ): third_party/sqlite/sqlite3.c third_party/sqlite/sqlite3.h
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -g $(ARCH_FLAGS) -fPIC -fvisibility=hidden -pthread $(SQLITE_FLAGS) -MMD -MP -c $< -o $@

build/obj/$(FLAVOR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(LOADER_OBJ): src/host/Loader.c src/device/Paths.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(LOADER): $(LOADER_OBJ) Makefile
	@mkdir -p $(dir $@)
	$(CC) $(LOADER_OBJ) $(ARCH_FLAGS) $(LOADER_LDFLAGS) -o $@.full
	$(OBJCOPY) --only-keep-debug $@.full $@.debug
	cp $@.full $@
	$(STRIP) --strip-debug --strip-unneeded $@
	$(OBJCOPY) --add-gnu-debuglink=$@.debug $@
	rm -f $@.full

$(LIBRARY): $(APP_OBJECTS) $(CONFIG_HEADER) Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(APP_OBJECTS) $(ARCH_FLAGS) $(LIBRARY_LDFLAGS) $(LIBRARY_LIBS) -o $@.full
	$(OBJCOPY) --only-keep-debug $@.full $@.debug
	cp $@.full $@
	$(STRIP) --strip-debug --strip-unneeded $@
	$(OBJCOPY) --add-gnu-debuglink=$@.debug $@
	rm -f $@.full

deps:
	third_party/build.sh

deploy: all
	DEVICE=$(DEVICE) REMOTE=$(REMOTE) tools/dev/deploy.sh

run: deploy
	ssh $(DEVICE) $(REMOTE)/mister-gui

package-release: all
	tools/dev/package-release.sh

# Video experiments (see _vnext/SCREENSCRAPER-POC.md): standalone, statically linked tools that
# need the FFmpeg libraries from `third_party/build-ffmpeg.sh`. Not part of the GUI or its release.
VIDEO_POC := build/poc/videobench build/poc/videoplay
FFMPEG_LIBS := -lavformat -lavcodec -lswscale -lswresample -lavutil

build/poc/%: poc/%.cpp poc/videodec.h Makefile
	@mkdir -p $(dir $@)
	$(CXX) -std=gnu++14 $(COMMON_FLAGS) -pthread -I$(SYSROOT)/include poc/$*.cpp \
		-static -L$(SYSROOT)/lib $(FFMPEG_LIBS) -lm -pthread -o $@
	$(STRIP) --strip-debug $@

poc-video: $(VIDEO_POC)

# The rendering benchmark's device runner (docs/GPU.md): the framework's Fancy Screensaver scene, the CPU renderer and
# the host's framebuffer present, in one static ARM binary. A development tool, not part of the GUI or a release.
SAVERBENCH_SRC := poc/saverbench.cpp $(wildcard src/ui-framework/bench/*.cpp) $(wildcard src/ui-framework/render/soft/*.cpp) \
                  src/host/Framebuffer.cpp
SAVERBENCH_SRC := $(filter-out src/ui-framework/bench/main.cpp,$(SAVERBENCH_SRC))

build/poc/saverbench: $(SAVERBENCH_SRC) $(wildcard src/ui-framework/bench/*.h) Makefile
	@mkdir -p $(dir $@)
	$(CXX) -std=gnu++14 $(COMMON_FLAGS) -pthread -Isrc -Isrc/host -I$(SYSROOT)/include -I$(SYSROOT)/include/freetype2 \
		$(SAVERBENCH_SRC) -static -L$(SYSROOT)/lib -lfreetype -lpng16 -lz -lm -pthread -o $@
	$(STRIP) --strip-debug $@

poc-saverbench: build/poc/saverbench

clean:
	rm -rf build

-include $(DEPS)
