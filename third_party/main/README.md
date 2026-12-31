# The pinned MiSTer Main

`MiSTer_gui` here is the MiSTer program (Main_MiSTer) that every release ships and every update installs: odelot's RetroAchievements
fork of Main_MiSTer, brought up to date with upstream, plus our patches (`patches/*.patch`: `0001-autostart-gui` and `0002-mgl-first-matching-file-entry`). It is committed to the
repository on purpose.

**Why it is pinned.** What is tested here must be what is released. A fresh clone or build would take whatever upstream or the fork
has by then, and a change there could break a release that was never tested. Nothing in the release or deploy path fetches or builds
a Main: `tools/dev/package-release.sh` and `tools/dev/deploy.sh` take this file and refuse to run if it does not match `main.pin`.

| File | Content |
| --- | --- |
| `MiSTer_gui` | The binary (ARM hard-float, GLIBC <= 2.31, GLIBCXX <= 3.4.28). |
| `main.pin` | Its sha256, the fork and upstream commits, the merge and build commits, the sha256 of our patch, the pin date. |
| `merge-resolution.diff` | How the merge conflicts of upstream into the fork were resolved (`git show --cc` of the merge commit). |
| `patch-and-adaptation.diff` | Our patch as applied on top of the merge, plus the two compile fixes the merge needed. |

The two diffs and the commits in `main.pin` are the corresponding source (the programs are GPL-3.0): fork commit + upstream commit,
merge with the resolution, patch and adaptation. `third_party/Main_MiSTer_RA/` (git-ignored) is the working checkout.

## Adopting a new Main

Only on purpose, and never right before a release.

1. `tools/dev/sync-ra-main.sh` fetches the fork and upstream, merges, applies the patch, builds in the checkout and checks the binary.
   It stops at conflicts; fix them in `third_party/Main_MiSTer_RA`, commit, and run `tools/dev/sync-ra-main.sh --build`.
2. Test it on a device first: `MAIN=third_party/Main_MiSTer_RA/bin/MiSTer tools/dev/deploy.sh`. Cover a non-RetroAchievements core, a
   RetroAchievements core with a login, controllers, the disc drive, Arcade and returning to the GUI from a game.
3. Only then `tools/dev/pin-main.sh` (copies the binary here and writes `main.pin` and the diffs), commit, note the upstream commit in
   `CHANGELOG.md`.

`tools/dev/pin-main.sh --check` verifies that the binary matches `main.pin`.
