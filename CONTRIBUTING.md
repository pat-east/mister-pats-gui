# Contributing

Thanks for wanting to help with MiSTer Pat's GUI. These rules are for everyone who sends an issue or a pull request, and for the AI tools
working for them. **Must** and **must not** are meant literally.

## Principles

The GUI is there to spend less time figuring out MiSTer and more time playing ([README.md](README.md#why)). Four premises decide:

- **Easy to use:** a controller is enough to browse and start games from the couch.
- **Easy to understand:** every screen, setting, status and next step explains itself in plain language.
- **Easy to configure:** useful choices are in the GUI. Nobody has to find and edit a configuration file.
- **Easy to maintain:** installation, updates, library care and recovery are understandable and safe.

What follows from them:

- Manuals and configuration files are not needed to use a feature. Clear focus, button hints, predictable navigation and useful status
  messages are part of that.
- The user stays out of the MiSTer menu as far as possible.
- When two approaches work equally well, the simpler one wins.
- The hardware sets the limits: every pixel is drawn by the CPU.
- **Specification before implementation.** It starts with the documentation.

## Before you write code

- **A bug fix** can go straight to a pull request.
- **A new feature or a change in behaviour** starts with an issue. Describe the need first, then your idea. This saves you from building
  something that is going to be solved another way.
- It then gets a specification, `docs/issues/ISSUE-<number>-<short-name>.md` ([template](docs/issues/README.md)). The code follows once the
  maintainer has agreed to it.
- A pull request commits neither side: it may be merged, changed, or declined, and there is no promised date.

## Pull requests

- One feature or fix per pull request.
- Write code, comments, UI text and documentation in English.
- Add or adjust tests for what you change.
- Update the documents under `docs/` that describe the behaviour. Leave `VERSION` (`release.mk`) and `CHANGELOG.md` to the maintainer.
- Say what you tested and where: on your computer, on a MiSTer, in which display modes.
- **No AI attribution.** Commits and pull request descriptions must not contain "Generated with ..." or `Co-Authored-By` lines for AI tools,
  and code, comments and documentation must not name them as authors. Using such tools is fine; you are responsible for the result.

## Rules of the project

**The SD card**

- SD cards wear out. Keep reads and writes to what is needed: no tight polling, no repeated scans, no frequent saving.
- Nothing may retry by itself in a loop.
- Change only files the feature owns.

**Screens and controls**

- Every screen, flow and dialog must work in **Full HD, CRT 480p and CRT 240p** ([docs/CRT.md](docs/CRT.md)). A smaller mode shows less at
  once and drops no function.
- Everything must work with a game controller, with visible focus and button hints.
- Games are shown as artwork and tiles, not as a file browser.
- Read [docs/DESIGN.md](docs/DESIGN.md) before changing the interface.
- If a complex feature is unsuitable or uncomfortable to handle with a controller, consider adding an API
  ([docs/API.md](docs/API.md)) and giving the complex parts to the
  [companion app](https://github.com/pat-east/mister-pats-gui-companion).

**UI framework** ([UI-FRAMEWORK.md](src/ui-framework/docs/UI-FRAMEWORK.md), [components](src/ui-framework/docs/components/))

- The GUI is built on the UI framework. It must be used, and everything drawn on screen must be a UI component.
- If no component fulfils the need, extend one: add an option, or derive from it.
- Avoid a component explosion. Prefer an option on an existing component to yet another derived class.

**Device**

- The target is the DE10-Nano: two 800 MHz ARM cores and no GPU. The GUI must stay responsive while background work runs.
- This is a frontend. It does not change FPGA behaviour or how MiSTer loads cores.

**Data** ([docs/DATABASE.md](docs/DATABASE.md))

- Access goes through the ORM layer. There is no SQL outside `src/device/db/`.
- No blobs: pictures and videos stay files.
- The schema only grows.

**Layers** ([src/README.md](src/README.md))

- `src/ui-framework/` includes nothing from the other trees.
- `src/app/` includes only the framework and itself.
- `src/host/bridge/` connects the GUI to the services in `src/device/`.

**Copyright and third-party software**

- The project does not ship, download or link ROMs, BIOS files or other game data, or any other copyrighted material of any kind.
- A new external library, or any other third-party work (as with SQLite), needs its license checked first. The maintainer must confirm it
  explicitly before it is added.
- It is then documented in [README.md](README.md) and [NOTICE](NOTICE).

**The MiSTer program**

- `third_party/main/` is pinned. Pull requests must not replace the binary; propose changes to it in an issue.

## Code

- C++14. A new third-party dependency starts with an issue (see "Copyright and third-party software").
- Follow the style of the file you are in: names, layout, line width. Do not reformat code you are not changing.
- One class per file in `src/device/`.
- Reuse before you write: search for an existing helper or service. The same rule in two places gets one home.
- Comments are short and say why, not what.
- Add no new compiler warnings (`-Wall -Wextra`).
- No file access, network or other slow work in the render and input path. Long work runs as a background job that can be cancelled.
- Handle failures. The user reads in plain words what went wrong and what to do, and technical detail goes to the log.
- A bug fix comes with a test that fails without it, where the host tests can reach it.
- Keep the diff to the task: no unrelated clean-ups or renames.
- Read your whole diff before you open the pull request, also when a tool wrote it. You must be able to explain every line.

## Build and test

Tests run on macOS or Linux and need no MiSTer. They use a C++ compiler, `make`, `pkg-config`, FreeType, libpng, libjpeg, zlib and Ruby.

```sh
tools/dev/check.sh yaml tests app layout api   # on your computer
tools/dev/check.sh arm                         # cross-build, needs the ARM toolchain
```

Run them before you open the pull request. Building for the device is described in
[docs/INSTALL.md](docs/INSTALL.md#building-from-source), the other scripts in [DEVELOPER.md](DEVELOPER.md).

## License

The project is licensed under the [GPL-3.0](LICENSE). Your contribution is published under the same license.
