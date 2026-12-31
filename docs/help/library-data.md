---
title: Your library data
summary: Where favorites, playlists and settings are kept, what happens when you move game files, and how to back up and restore.
github: docs/DATABASE.md
---

# Your library data

The GUI keeps the game list, favorites, playlists, recently played games and settings in a database on the SD card. Your game files are never changed.

## After an update from an older version

At the first start the GUI asks to move your library over. It reads every game file once, which takes a few minutes with a large collection. The old text files stay on the card. Skip keeps the GUI on the old files and it asks again at the next start.

## Moving and renaming games

Move or rename game files and then scan the library. The GUI recognizes a game by the content of its ROM, so it keeps its favorite, its playlist entries and its chosen version, wherever the file is and whatever it is called. A zip with several ROMs lists each of them.

Disc games and files over 4 MB are not read through. The GUI takes a fingerprint of parts of the file (for a CHD the checksum in its header) while it scans. If a moved file could be one of several, it is not assigned by guess: nothing is lost, and an assistant connected through MCP can tell the GUI which file it is.

A game on a USB drive that is not plugged in is offline. It is back with the drive.

## Where the data is

- `/media/fat/mister-pat/db/pats.db`: your data.
- `/media/fat/mister-pat/db/backups/`: a copy a day, the last 7 days and 4 weeks. The GUI takes the newest sound copy when the database is damaged.
- `mister-pat-backups/database/` on each USB drive: the newest copy, so that a broken SD card does not take the backups with it. **Settings → System → Database backups on USB** turns this off. The copies contain your saved keys and passwords, so treat the drive like the card.
- Box art, pictures and videos stay files and are not in the database. They can be downloaded again.

## Back up and restore

**Settings → System → Back up GUI settings** writes favorites, recently played, playlists, version choices and settings to a USB drive. To restore, run `/media/fat/mister-pat/tools/restore-mister-pat.sh` with the archive over SSH and restart the GUI, or send the archive through the API.

Do not copy `pats.db` while the GUI runs. Take a file from `db/backups/` instead.

**After a new SD card:** install the GUI, leave it through the MiSTer menu, copy the newest `pats-YYYYMMDD.db` from `mister-pat-backups/database/` on the USB drive to `/media/fat/mister-pat/db/pats.db` (delete `pats.db-wal` and `pats.db-shm` beside it) and start the GUI again.
