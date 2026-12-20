---
title: BIOS files
summary: Check which BIOS and boot files your systems still need, what the states mean, and how to put a missing file in place.
github: docs/API.md
---

# BIOS files

Some cores cannot start a game without a BIOS or boot file (PlayStation, Sega Saturn, Mega CD, Neo Geo and others). The BIOS check lists those files, says which ones are on your card or USB drive, and tells you where a missing one belongs. It only looks. It never downloads a file and never points to a place to get one.

## Open the check

Open **Settings → System → BIOS files**. The first visit starts a check in the background. It takes a few seconds and only reads files that are new or have changed since the last check. The page shows when it last ran. **Check now** runs it again, for example after you copied a file.

The page shows the systems you have games or a core for. Press **Y** to switch between **My systems** and **All systems**, which lists every system the check knows.

On the Systems tab a tile says **BIOS missing** under its name when a required file is missing, has the wrong size or cannot be read. A system that has no core says **No core** instead.

## What the states mean

| You see | Meaning and what to do |
| --- | --- |
| Present | The file is there and matches a version the check knows. A name is shown next to it only where BiosDB has one (for example the region of a Mega CD BIOS). |
| Missing | The file is not there. Put it into the folder shown next to it (on the SD card or a USB drive). |
| Unknown version | The file is there, but it is not one of the versions the check knows. If the games start, you can ignore this. |
| Wrong size | The file has a size that no known version has. It may be cut off or the wrong file. Replace it. |
| Cannot be read | The file is there but could not be read. Check the card or the drive. |
| (optional) | The core starts without this file. It only matters for certain games or regions. |

Only a required file turns the tile to "BIOS missing". A missing optional file never does.

## Put a file in place

The page names the file and the folder, for example `boot.rom` in `games/PSX`. Copy it there the way you copy any file to the MiSTer: a card reader, FTP, SSH or a network share. Then run **Check now**. The community BIOS checker page tells more about the files: https://takiiiiiiii.github.io/MiSTer_FPGA_BIOS_Checker/

If you use the API or an assistant connected through MCP, the file can also be uploaded straight into its folder. That needs **Allow managing games** in Settings → System → API. An uploaded BIOS file that replaces an existing one keeps the old file in `mister-pat/bios-backup/`. Deleting a BIOS file through the API saves it there first as well.

## Good to know

- The list of known files and versions is built into the program and comes with each update. It comes from the community BiosDB project (MIT licence); the program holds names, sizes and checksums, no files and no links.
- The check looks for each file under the name and in the folder the core uses, then compares its checksum with the known versions.
- The check does not look into the zip files of Neo Geo sets. It compares the whole file.
- Arcade games are not part of this check.
