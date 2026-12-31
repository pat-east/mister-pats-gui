# Measurements before the database decisions

**Status:** first measurements taken (2026-12-27, table "Results"); the rest is planned. Owner decision 2026-12-27: what does not work, does not get built; so we measure first, and the numbers decide. This page lists
every measurement, what it decides, the pass criterion, what happens if it fails, and where it runs. It belongs to [DATABASE.md](DATABASE.md) and [CURATION.md](CURATION.md).

## Ground rules

- **Host first.** Everything that can be answered on a computer is measured there first (M0, M6, and the host baselines of M4, M5, M8). The host numbers only tell the order of
  magnitude; the two 800 MHz Cortex-A9 cores and an SD card are slower, so every number that matters is measured again on the device.
- **Device measurements need the owner's yes, one by one.** Each is announced with what it does, where it writes, how long it takes and how it is stopped. They follow the standing rules: **read-only** on the user's data; a scratch folder
  (`/tmp`, or `/media/fat/mister-pat/bench/` for the ones that must be on the card, removed afterwards) is the only place that is written; no copy of the GUI is started; no reboot unless a test cannot be done without it and the owner agreed to it; a
  hard time limit on every run, and no run next to a game that is being played.
- **One tool, not the GUI.** The measurements use a small benchmark program (`tools/dev/bench/`, built with the same pinned SQLite, the same RapidFuzz and the same ARM toolchain), so a measurement does not change the GUI and the GUI does not have to run.
- **Real data, read only.** The owner's `gamesdb/*.tsv` and `game-info-launchbox/` are copied to the computer (a read from the device), and a generator makes a synthetic library of 5,000, 20,000 and 50,000 games for the sizes the owner's library does not reach.
- **Numbers go into this page** (date, device, build, result) and into the decision they belong to. A result that fails the criterion is written down as well, with the fallback that applies.

## The measurements

| # | Question | How | Pass | If it fails | Decides | Where |
|---|---|---|---|---|---|---|
| **M0** | Does the harness build and run: pinned SQLite (WAL, the compile options of DATABASE.md section 2), RapidFuzz, the ORM's first skeleton, a synthetic library generator? | `tools/dev/bench/` for host and ARM | builds, runs, prints a table | fix the harness | everything below | host, then device (build only) |
| **M1** | **WAL on the card (S0).** Do two processes share one WAL file on the card's file system, and is it safe against a power cut? | Two processes (a writer in a loop, a reader that follows `data_version`) on `/media/fat/mister-pat/bench/`; `PRAGMA integrity_check` after each of at least 20 power cuts (the plug pulled by the owner during the write loop) | no corruption in 20 cuts; the reader sees every commit | fall back in the order of DATABASE.md section 3: exclusive mode with one process, or the working copy in RAM with snapshots | the journal mode, the process model, rule 6 | device, **needs the owner at the device**, power cuts |
| **M2** | What does a commit cost, and how much does a batch write? | Batches of 1, 100, 500 statements and a first load of 60,000 rows; WAL against the rollback journal; `page_size` 4,096 against 8,192; with the card's real mount options (`sync`?). Counts the bytes written | a 500-statement batch commits in under 200 ms; the first load of 60,000 rows in a few minutes | smaller batches, larger flush windows, the RAM variant | `page_size` (fixed forever), the batch limits (500, 30 s, 1 MB), the `bulk` kind | host baseline, device |
| **M3** | How long does `CREATE INDEX` take on a filled table, and does the interface keep running? | Index on 100,000 and 300,000 rows in the worker thread while the main thread runs a render-like loop at 60 Hz and records every late frame | the longest stall of the loop under 50 ms; the time per row gives the constant of the estimate | the index build gets a lower priority and slices; the pages say "about" and warn | the constant for the progress estimate, the `deferred` class, the wizard's wording | device |
| **M4** | Loading and looking up: how long to read 50,000 games and 60,000 files into the in-memory structures, with how much memory, and how fast are the lookups the code needs (by path, by title key, by work, by hash)? | `stream` of the registry tables on a database of 5,000, 20,000, 50,000 games; page cache of 32 MB; the resident size of the process; the timing of each named query | start-up load under 1 s for 20,000 games and under 3 s for 50,000; every lookup under 5 ms | a smaller cache cap, a lazier load per system, a smaller read | the cache cap, whether `Library` reads per system, the indexes of 3.4 | host baseline, device |
| **M5** | **Fuzzy search (S1).** How long does `fuzzy_*` take over all keys, over one system, with and without the cutoff, and what does an FTS5 trigram table as a filter cost (size, build time, query time)? | The four functions registered in the harness on 20,000, 150,000 keys; the same with `MATCH` on a trigram table; the corpus of M6 for the hit rate | all systems under about 150 ms with the filter, one system under 150 ms without it; the filter's index under 15 MB | no fuzzy search; exact search over all names (aliases) remains | whether fuzzy search is built, with or without FTS5, and the exemption of DATABASE.md open decision 13 | host baseline, device |
| **M6** | **The title rule on real titles.** How many games group correctly, where does the rule go wrong, how many names collide, how many aliases does the LaunchBox import hold? | The owner's game list and the import (host only, read only): the `TitleKey` module against a hand-checked sample of at least 500 titles per large system, in the manner of the 1,734-title measurement of `LibretroIndex` | at least 97 % of the sample group correctly; every wrong group is understood | change the steps of the rule, never add fuzziness to it | the normalization steps, `tbl_game_title.gtt_title_key`, the alias source (3.14, question 12) | **host only** |
| **M7** | How fast can fingerprints be taken without slowing the GUI? | `fp1` on 2,000 files from the SD card and from a USB drive at 5 MB/s and at full speed; the render loop of M3 alongside | 20,000 files in about 15 minutes of idle time with no frame stall over 50 ms | fewer or smaller blocks, a lower rate, only for games with user data | the block size and count of `fp1`, the rate, the idle rule | device |
| **M8** | What does the scan cost with the database? | Insert of 60,000 files and 50,000 games as one `bulk` run (chunked) and the diff scan of an unchanged library (it must write nothing) | the first scan no slower than twice today's "Build game list"; the second one writes 0 rows | smaller chunks, a different diff structure | the scan design of 3.9, the first-read page's wording | host baseline, device (read-only walk of the real library) |
| **M9** | Size and memory: what do SQLite (with and without FTS5), RapidFuzz and the ORM add to the binary and to the resident size of the GUI and of the API service? | Build sizes, `/proc/<pid>/status` of the harness with a database loaded | binary +1 MB at most; the service stays within 15 MB idle and 25 MB in a search | smaller caches, FTS5 left out, the service reads per request | the compile options, the budgets in `docs/API.md` | host, device |
| **M10** | **Roots.** Does the MiSTer's Linux give a volume id for the SD card and USB drives, and what are the mount options and file systems? | Read only: `ls -l /dev/disk/by-uuid`, `blkid`, `mount`, `/proc/mounts`, `df`, and the contents of `gamesdb/roots.tsv` | a stable id per drive | the probe path stays the key, with the weakness noted in 3.14 | `tbl_root` recognition, `sync` mounts (feeds M2) | device, read only |
| **M11** | The real sizes: how many games, files, favorites, playlist entries, history entries, info files, how large is `mister-pat/`? | Read only: `du`, `wc -l`, `ls` over the files of DATABASE.md section 10 | none; these are inputs | none | the estimates of 3.12, the wizard's time, the size of the backup set | device, read only |
| **M12** | **Restart of the GUI around a game.** The GUI exits when a game starts and starts again afterwards. How long does it take from process start to the first list, with a warm and with a cold page cache, for 50,000 games? Where does the time go: reading the file, building `Library` and the lists, drawing? Does a core such as Saturn or PSX evict the cached file while it runs? | Harness with a database of the estimated size (3.12): time stamps at open, end of the first library read, first list; once right after a restart of the harness (warm), once after dropping the cache on the host or with a large read on the device; `/proc/meminfo` before and after a large core has run (owner present, read only on the running system) | first list in under one second warm; under three seconds cold | none needed if met. Otherwise in this order: a snapshot of the built lists in a RAM file under `/dev/shm`, read back at start (DATABASE.md, section 3, "Keeping the data in memory between runs"); lazy building of the lists the first screen does not show; a database holder process only as the last resort | decision 14 of DATABASE.md | host, device |

## Order

1. **Host only, no device:** M0 (harness), M6 (needs the owner's exported lists), the host baselines of M2, M4, M5 and M8 with a synthetic library. A week of work at most, and it already
   answers whether fuzzy search and the title rule are worth the device time.
2. **Device, read only:** M10 and M11 (a few `ls`, `cat`, `blkid`, `du`), after the owner's okay.
3. **Device, benchmark binary:** M2, M3, M4, M5, M7, M8, M9, M12 in one session with the owner present at the beginning, each run announced and limited.
4. **Device, power cut:** M1 last, because it is the only one that needs the owner's hands and can interrupt a run in the middle.

## What each failure changes

| Result | Consequence |
|---|---|
| M1 fails (WAL unsafe) | exclusive mode with the GUI as the only database process, or the RAM working copy with snapshots (DATABASE.md section 3); the rest of the design holds |
| M2 shows `sync` mounts making each commit slow | larger flush windows, the `user` kind commits once per request but never in loops, the RAM variant for `soon` and `bulk` |
| M3 shows stalls | the index job gets a lower priority and builds in slices of rows; the first read's page warns |
| M4 or M8 miss their budgets | the registry loads per system, not whole; the scan inserts in smaller chunks; the structure of the tables is reviewed before the freeze |
| M5 fails | no fuzzy search; exact search over every name (aliases) and the `similar_title` suggestions only in the review lists, computed in batches |
| M6 below 97 % | the rule's steps change; if it does not reach it, the grouping is left to `GAME-VERSIONS.md` as it is and `title_key` is only a lookup |
| M7 too slow | `fp1` reads less; moves of games without user data become proposals only |
| M12 over budget | the snapshot of the built lists (a RAM file under `/dev/shm`), then lazy building; no separate process for the database |
| M9 over budget | FTS5 stays out; the service answers fuzzy searches with `501` and keeps to exact |

**Nothing is frozen before M1, M2, M4 and M6 are in.** They decide the journal mode, `page_size`, the lookups and the title key, which are the parts of the first schema that cannot be changed later.

## Results

The owner's device (exFAT card mounted `sync`, 43 systems, 14,713 games), SQLite 3.55.0, 2026-12-27.

| Measurement | Numbers | Verdict |
|---|---|---|
| M1 without the power cut (`tools/dev/bench/dbbench.c`) | two processes, 200 commits, all seen by the reader, integrity check clean | WAL works |
| M1 power cut (`tools/dev/powercut-test.sh`, 2026-12-27) | 1 of the 20 planned cuts: integrity check clean, only whole commits, no commit lost, GUI database unharmed; exFAT only marked the volumes as not unmounted | passed, weak evidence: one cut. The repair from backup (DATABASE.md, section 9) covers damage |
| M2 | commit of 1 row 6 ms; 500 rows 69 ms; 40,000 rows in one commit 4.2 s | within the criterion |
| M4 (`tools/dev/bench/dbcompare.cpp`) | load 83 ms flat, 86 ms database; all lists 215 ms flat, 252 ms database; in the GUI 162 ms | met |
| Take-over | game list 3.0 s, unchanged 0.3 s; first start of the GUI 4.2 s for the library | once |
| Writing favorites (204 entries) | one added or removed 31 ms (only the difference is written; rewriting the whole list was 100 ms) | met |
| Build game list into the database (`tools/dev/bench/dbscan.cpp`) | full scan 57 s with the Arcade check cache, one system 2 s; same systems, games and Arcade groups as the game list | met |
| Same library on both sides | systems, games, media folders, Arcade groups, lists: no difference | |
