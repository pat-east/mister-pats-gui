---
title: Game folders
summary: Choose where your games are read from, add a mounted network share, and merge a system that is in several folders.
---

# Game folders

**Settings → Library → Game folders** lists where the GUI looks for games. The SD card and USB drives are on by default. Each one
holds system folders as `games/<System>` or directly as `<System>`.

## Add a folder

Choose **Add folder** and type the path, for example `/media/cifs`. The folder holds system folders the same way a drive does. The GUI
does not mount anything: set up a network share as you do today (for example with `cifs_mount.sh`). **X** removes an added folder.

## System in two folders

- **Largest folder only:** the folder with the most games is read, the others are left out.
- **Merge:** the games of all folders are listed together.

## Save

**Start** saves. The change applies once the game list is built again, which the GUI offers right away.

## Good to know

- Box art for games in an added folder is saved on the SD card, in `mister-pat/media`, so the folder can be read-only. Pictures that
  already lie in a `media` folder next to the games are used.
- When a share is not mounted its games stay in the list but cannot start. Building the game list stops and says so; mount the share or
  switch the folder off.
- Cores and Arcade games are read from the SD card and USB drives only.
