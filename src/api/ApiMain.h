#pragma once

// Entry point of `mister-gui --api-service [--config FILE] [--state-dir DIR]` (docs/API.md). The two options exist for development and tests; the
// device uses the defaults.

namespace api {

int apiServiceMain(int argc, char **argv) noexcept;
// `mister-gui --type-keys KEY...`: types the keys on the virtual keyboard, one after the other ("shift+2" is a combination, "wait:5" pauses
// five seconds), then ends. The GUI starts it for the automatic start of a Commodore 64 disk (Launcher::autoStartDisk); it outlives the GUI.
int typeKeysMain(int argc, char **argv) noexcept;

}  // namespace api
