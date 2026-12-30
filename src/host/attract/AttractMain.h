#pragma once

// `mister-gui --attract [queue-file]`: the attract mode's helper process. It outlives the GUI (the GUI exits when a game starts), keeps the
// games coming and watches the input devices. Lean on purpose (docs: _vnext/ATTRACT-MODE.md): no assets, no GUI services, no SD card writes,
// no network, no threads. tools/dev/check-attract-lean.sh keeps it that way.

namespace attract {

constexpr const char *kWorkDir = "/tmp/mister-attract";
constexpr const char *kQueueName = "queue";

int attractMain(int argc, char **argv) noexcept;

}  // namespace attract
