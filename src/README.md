# Source layout

All sources live in five trees below `src/`.

```
src/
  device/            the MiSTer's services, flat, one class per file: library and game database, scanning, artwork and
                     scrapers, disc drive, updates, Wi-Fi, Bluetooth, launcher, preferences, helpers; db/ holds the SQLite layer, the only place with SQL
  api/               the HTTP API and MCP server (docs/API.md): `mister-gui --api-service`, a second process of the same binary
  host/              the process around the new GUI: App (frame loop), main, Loader.c, framebuffer, input, console, sounds
    bridge/          adapters that connect the new GUI to the services
      settings/      one adapter per Settings category
  ui-framework/      the UI framework: core, render/soft, kit, platform/host, demo, docs, assets, tools
  app/               the new GUI on the framework: tabs, settings/, host/ (PNG runner), docs, PARITY-*.md
```

The Classic GUI (screens, widgets, tabs) and its drawing code (Canvas, Font, Theme) were removed in 0.9.4; their sources are
in the Git history before that change. What was left of the old code base is named by its role: `device/` is device code the
new GUI needs, `host/` runs it. The host draws its own few screens (splash, error dialog, crash screen) with the framework:
`host/bridge/HostScreens.*`.

## Layering rules

- **`src/ui-framework/` knows nothing.** It includes only itself and the standard/system libraries; never
  `app/`, `device/` or `host/`. Its host build (`make -C src/ui-framework`) has the include root `src/` and
  cannot even see the device headers.
- **`src/app/` includes only the framework and itself** (`"ui-framework/..."`, `"app/..."`), plus the standard
  library. It reaches the device only through the interfaces it defines (`app/Library.h`,
  `app/settings/*Service.h`, `app/Look.h`, ...). Its host build (`make -C src/app run`) renders every tab from
  sample data without a device.
- **`src/device/` knows no GUI** (no `app/`, no framework, no `host/` classes; it may use `Preferences`' enums and
  the shared helpers it already includes). New services go here.
- **`src/api/` includes the standard library, `third_party/httplib` and `src/device/`** (bare names, plus its own headers as `"api/..."`). It
  knows no GUI and no framework. The GUI only starts and stops it and reads its state file (`host/bridge/`). Host build: `make -C src/api [run]`
  (`build/api-service`, tried with curl); checks: `tests/api_test.cpp`.
- **`src/host/bridge/` implements the app's interfaces on top of the services**
  (`AppLibraryAdapter`, `LookBridge`, the settings adapters, and the hosting screens `PatsGuiScreen` and
  `WireframesScreen`). It is the only place that includes both device and app/framework headers.

## Include convention

The ARM build compiles with `-Isrc -Isrc/device -Isrc/host` (device and host headers are written as bare names); the host builds of the framework and the app use `-I..` (that is
`src/`).

| Header of | Written as | Resolves to |
| --- | --- | --- |
| framework | `"ui-framework/kit/List.h"` | `src/ui-framework/kit/List.h` |
| app | `"app/Tab.h"`, `"app/settings/SettingsPage.h"` | `src/app/...` |
| device / host | `"Library.h"`, `"Canvas.h"` (bare names) | `src/device/Library.h`, `src/host/Canvas.h` |
| bridge | `"bridge/PatsGuiScreen.h"`, `"bridge/settings/AdapterEnv.h"` | `src/host/bridge/...` |
| tests (`tests/`) | `"../src/device/Alphabet.h"` | `src/device/Alphabet.h` |

## Builds

| Target | What it builds |
| --- | --- |
| `make` (repository root) | the ARM library and loader: `src/device`, `src/host` (with `bridge/`), `src/ui-framework` (without `demo/main.cpp` and `platform/host`) and `src/app` (without `host/`); objects in `build/obj/release/<tree>/...` |
| `make -C src/api [run]` | the host build of the API service (`build/api-service`); `run` serves port 8080 with a throw-away token |
| `make -C src/ui-framework [run]` | the host library and the UI Wireframes demo (`build/ui-demo`), PNGs in `src/ui-framework/build/out` |
| `make -C src/app [run]` | the host runner of the new GUI (`build/app-render`), PNGs in `src/app/build/out` |
| `make -C tests` | host-side checks of device code |

Documents: `src/ui-framework/docs/` (framework design, components, accessibility, i18n), `src/app/README.md` (the
new GUI, its rules and the library interface), `src/app/PARITY-*.md` (the comparison with the Classic GUI),
`src/app/settings/PORTING.md` (the Settings port).
