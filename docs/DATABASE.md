# Database (SQLite)

**Status:** design; owner decisions 2026-12-27. On for every device since 0.10.21 (development; owner, 2026-12-30): there is no switch and no way back to the flat files. Built so far: the connection, the migrations, the schema version and plain repositories, the automatic backups and the repair (`src/device/db/`). The table descriptors and the write queue described below are not built. The steps and their progress are in [MILESTONES.md](MILESTONES.md). **Read it at the start of every task** (`AGENTS.md`, `CLAUDE.md`): it holds the rules for everything that stores data.

**Goal:** one SQLite file is the **primary source** for the GUI: the library inventory, user data, source data and **options**. The flat files go away. Existing users are brought over by a **wizard** at the first start of the release that needs it. The application reaches the database **only through
the ORM layer** (section 6), never with SQL. Game curation ([CURATION.md](CURATION.md)) is the first feature on it, and its tables are described there.

Why a database at all: the flat files (`preferences.txt`, `favorites.txt`, `history.txt`, `playlists/*`, `version-choice.txt`, `game-info/<key>.txt`, `gamesdb/*.tsv`, ...) each have their own format, their own loader and their own way of being damaged. They are read whole, cannot be looked up by key, cannot be shared safely by the GUI and the
API service, and every new feature adds another one. A database that is added to the binary as a library (not a service) removes all of that.

## 1. The rules

| # | Rule | Consequence |
|---|---|---|
| 1 | **Flexibility over complexity** | Values are strings. A state, a source or a kind is a `TEXT` column with a name ("override", "screenscraper", "moved"), never a number from an enumeration and never a `CHECK`. Unknown values are read and kept, not refused |
| 2 | **Narrow tables, no inflation of columns** | Settings are rows `(name, value)`, never one column per setting. The same holds for every table: see "the column test" in section 5 |
| 3 | **Extensibility** | A new field is a new column and it is **always nullable**; `NULL` means "not known yet". No `NOT NULL`, `CHECK`, `REFERENCES` or column `UNIQUE`: constraints cannot be changed later without rebuilding a table. Where uniqueness matters it is a **unique index** (an index can be replaced) plus the ORM's upsert |
| 4 | **Compatibility** | An update loses no information and refills no table. A new column starts as `NULL` and is filled when the data is next touched, or by an optional background job. Old and new binaries open the same file |
| 5 | **Migration framework** | Updates add columns and tables, in numbered, recorded migrations. **Nothing is ever removed afterwards**: no `DROP`, no `RENAME`, no type change This counts from the official rollout of the database, the first release with it on for everyone (0.11.0). Until then the schema may still change directly: the revision is raised, the old file is set aside and the migration wizard runs again from the flat files. What was changed only in the database is not carried over (owner, 2026-12-28). |
| 6 | **Performance** | The database is read into memory at start (page cache sized to the file, up to a cap), so browsing never waits for the SD card |
| 7 | **Maintenance** | Writes are collected and committed as batches (section 8). A background source never causes more than one commit in five seconds on average |
| 8 | **Backups** | Automatic and regular, consistent snapshots of the file, kept in a rotation (section 9) |
| 9 | **Away from flat files** | State lives in the database, options included. What stays a file is listed in section 10 and has a reason (an image or other medium, an asset, a log, a rebuildable cache, a file that belongs to the MiSTer) |
| 10 | **Migration wizard** | The move into the database is one guided, safe step at the first start of the release that needs it (section 11) |
| 11 | **No blobs** | The database holds text, numbers and paths. Pictures, artwork, videos, archives and every other binary content stay files in the file system; a row stores the path. No column has the type `BLOB`; a lint test fails on one |
| 12 | **SQL only inside the ORM** | **The application never writes or contains an SQL statement.** All access goes through the ORM layer in `src/device/db/` (section 6). `sqlite3.h` and every SQL string exist only there; a lint test fails on SQL or on `sqlite3` anywhere else |
| 13 | **The GUI never waits for the database** | The GUI thread reads only from in-memory structures and queues its writes. Everything slow (migrations, building indexes, imports, the first read, backups) runs on a worker with a progress page or in the background, and the interface keeps drawing and answering input. Section 7 |

## 2. SQLite in the binary

SQLite is public domain, one C file (the amalgamation, `sqlite3.c` and `sqlite3.h`), so it compiles into the same binary on the ARM build and the host build. No shared library is shipped.

- **Pinned like the Main binary.** `third_party/sqlite/` holds the amalgamation of one tested version, `sqlite.pin` its version and SHA-256. A release never fetches a newer one. Moving to a newer SQLite is its own step: change the pin, run the tests and the fixtures of section 7, test on the device (the rule of `third_party/main/`).
- **Waiting for another writer:** a connection waits up to 5 minutes for the write lock. The GUI writes a scanned list in one transaction, about 40 s for 17500 games, and nothing another process writes meanwhile may be lost. **Reading takes no write lock:** reading a kept file writes only when it was edited by hand. (Until 2026-12-30 it did, and the wait was 5 s: the API service logged `database is locked` during a scan.)
- **Compile options:** `SQLITE_THREADSAFE=1`, `SQLITE_OMIT_LOAD_EXTENSION`, `SQLITE_OMIT_DEPRECATED`, `SQLITE_DEFAULT_MEMSTATUS=0`, `SQLITE_DQS=0`, `SQLITE_USE_URI`, `SQLITE_DEFAULT_WAL_SYNCHRONOUS=1`. JSON functions are part of the core. FTS5 stays out until the fuzzy search needs it as a candidate filter (adding it changes no stored data).
- **Fuzzy search runs inside SQLite, as functions of our own.** RapidFuzz (header-only C++11, MIT, pinned in `third_party/rapidfuzz/` with `rapidfuzz.pin`) is registered by the ORM on every connection as scalar SQL functions (`fuzzy_ratio`, `fuzzy_partial`, `fuzzy_token_set`, `fuzzy_wratio`, with `sqlite3_create_function` and the query kept as auxdata). That is compiled code, not a loadable extension (`SQLITE_OMIT_LOAD_EXTENSION` stays), and it adds no table. Only the ORM's named queries use them; the application never writes SQL (rule 12). `spellfix1` and sqlean's `fuzzy` are not used. If measuring on the device (spike S1) shows that scoring every key is too slow, an **FTS5 trigram table** is added as a candidate filter: compile with `SQLITE_ENABLE_FTS5`, a migration with a deferred index build (section 7). See CURATION.md, section 3.2.
- **Cost:** about 0.8 to 1 MB more binary. To be measured against the size and memory budgets (the API service may hold 50 MB resident, `docs/API.md`).

## 3. Where it lives and who opens it

- **One file:** `/media/fat/mister-pat/db/pats.db`. Always on the SD card, never on a USB drive (drives come and go). Backups next to it (section 9).
- **Two processes use it:** the GUI and the API service (`--api-service`, the same binary). Both open the file themselves, through the ORM.
- **Mode:** `journal_mode=WAL`, `synchronous=NORMAL`, and `FULL` for the commits of user changes (section 8), so a MiSTer that is switched off right after does not lose them. A commit appends to the write-ahead log (sequential, no second copy of the page), and the log is merged into the file at a checkpoint we choose, not after every commit. That is the least wear for a card and never leaves a half-written database after a power cut
  (the last commits can be lost, the file is not corrupt).
- **Measurements before decisions** (owner, 2026-12-27): nothing in this page is final until the numbers of [DB-MEASUREMENTS.md](DB-MEASUREMENTS.md) are in. M1 is the spike S0 below, M5 is the fuzzy-search spike S1.
- **Spike S0 before anything else is built:** WAL needs working file locks and a shared-memory file on the card's file system (exFAT or FAT32), and the card may be mounted with `sync`. The spike runs two processes against one file on the real device, with a power-cut test (pull the plug during a write loop, repeat, `PRAGMA integrity_check`). If WAL
  fails there, the fallback is, in this order: (a) `locking_mode=EXCLUSIVE` with the GUI as the only process that opens the file, the API service asking the GUI (the channel `boxart.set` already uses); (b) the working database on `/tmp` (RAM), copied to the card as an atomic snapshot at the intervals of section 8 and loaded again at boot. The rest of this page
  holds for all three; only the opening code inside the ORM differs.
- **Memory:** planned: the GUI sets the page cache to the size of the file (at most 32 MB) and reads the whole file once at start. Not built: both processes use SQLite's default, at most 2 MB of pages per process and file. The file's pages are held once, in Linux's page cache, for both; the lists built from them are each process's own (measured 2026-12-31 with 17,510 games: GUI 49 MB resident, API service 26 MB).
- **Visibility between the processes:** each process keeps what it needs in its own memory structures and treats the database as storage and meeting point. Changes of the other process are noticed with `PRAGMA data_version` (a cheap call, made by the ORM) when a screen opens and every few seconds on a timer, never in a tight loop.

### Keeping the data in memory between runs

The GUI ends when a game starts and starts again afterwards, so each run reads the database again. The file itself is quick to read (about 25 to 30 MB at 50,000 games, and Linux keeps it in the page cache after the GUI has ended while memory lasts). The costly part is building the structures that `Library` and the lists use. Options, in the order we would take them, and only if measurement M12 shows a need:

1. **Nothing.** The page cache and a fast build are enough (target: first list in under one second warm).
2. **A snapshot of the built lists** in a RAM file under `/dev/shm`, written when the GUI ends and read back at the next start. It is a cache, not data: a missing or outdated snapshot (a reboot, a changed `tbl_meta` change sequence) is ignored and the lists are built from the database. It holds no information that exists nowhere else, so rule 5 does not apply to it. No new process and no socket.
3. **A process that holds the database**, like the API service, with the GUI reading through a local socket. This is the last resort. It costs a socket round trip per query, breaks the direct ORM access of the GUI, would add to the API service's memory (budget 50 MB), runs only when the service is enabled, and makes the GUI depend on a second process.

The decision is open question 14.

### The cache database (owner, 2026-12-30; built)

A second SQLite file, `mister-pat/db/cache.db` (`src/device/db/Cache.{h,cpp}`), holds what the GUI can have again. It is used on every device, also while the database is not in use.

- **Nothing in it is needed.** The GUI works with it empty, or without the file at all. So it has **no migrations and no backup**: a file of another layout (`PRAGMA user_version`) is emptied, a damaged one is deleted, and both fill again.
- **It lives in RAM** (owner, 2026-12-30: spare the card, few reads and writes). The database that is read and written is `/tmp/mister-pat-cache.db`, shared by both processes; `db/cache.db` on the card is its copy. The card's file is read once after a start of the machine (`/tmp` survives the GUI being ended for a game).
- **The card is written rarely and in one piece** (`db::cache::persist()`: `VACUUM INTO` a snapshot in RAM, then 1 MB writes and a rename), and only when something changed: after a game list build or the wizard's import, after a cover run, after a cover set by hand, after the first start of a release, and when the GUI ends. A normal session writes nothing. What is lost when the power goes is built again.
- Downloaded cover lists never touch the card: their names are stored, the listing stays in RAM.
- **Measured on the device** (2026-12-30, 17525 games): the first start wrote the file once (6 MB). The next start wrote nothing to it, the version groups were there in 1.8 s and the cover index in 0.7 s (before, from the text files: 1.7 s and 1.8 to 2.1 s).
- **One table**, `tbl_cache (cch_name, cch_key, cch_stamp, cch_value)`, all text. The stamp is what the owner of an entry checks it with (size and time, the fingerprint of a list, a rule number).

| Name | Key | Value | Was |
|---|---|---|---|
| `rom-id` | path of a ROM | id, and what sampling would give | `romids.tsv` |
| `version-groups` | system | the grouped game list | `version-groups/` |
| `cover-list` | libretro platform and folder | the names it lists | `scrape-index/`, `disc-cache/index/` |
| `artwork-index` | box art folder | the file names, separated by `/` | `boxart-index.tsv` |
| `boxart-miss` | game path | system, title, path, sources asked | `boxart-misses.tsv` |
| `arcade-check` | `.mra` path | what the check found | `arcade-check.tsv` |
| `core-check` | installed file (and one entry for the time) | size, time, MD5 | `cache/core-check.tsv` |

- **Settings -> System -> Clear cache** (all display modes) empties the database in RAM, in place, since the API service may have it open, and deletes the card's file.
- **The old text files** are removed at the first start without a `cache.db` on the card. Nothing is taken over from them: after the update the ids, the cover lists and the check results are built once more, and "Missing box art" is empty until the next cover run.
- **Both processes open it**; a writer is waited for (30 s, its writes are short).
- **Not in it:** anything that takes online quota or hours to get back (ScreenScraper results, downloaded game facts such as `game-info-launchbox/`), so that "Clear cache" never costs that.
- `scrape-misses.txt`, the list of the last cover run that nothing reads back, is a log now: `logs/scrape-misses.txt`.


## 4. Schema conventions

*(Section 5 has the column test and the generic tables; this section is the short list of the naming rules.)*

- **Tables** are named `tbl_<name>`: lower case, `snake_case`, singular (`tbl_system`, `tbl_game_file`). The prefix marks a table in code, logs and SQL traces, and keeps every table name clear of reserved words.
- **Columns** are named `<code>_<name>`: the three-letter code of their table, an underscore, then the name in lower case `snake_case` (`sys_key`, `sys_name`, `sys_group`). A column name is therefore unique in the whole database, and a keyword such as `key`, `match` or `group` can never be a column name by itself. The unit is a suffix (`_bytes`, `_at`, `_seconds`).
- **Foreign keys** carry their own table's code plus the full name of the column they point to: `gam_sys_key` (in `tbl_game`) points to `sys_key`, `gfl_gam_id` (in `tbl_game_file`) points to `gam_id`. A join reads like a sentence and nothing needs an alias.
- **Primary keys:** a single generated key is `<code>_id`; a natural key is `<code>_key` (`sys_key`).
- **Indexes** are `ix_<table without tbl_>_by_<columns without the table code>`, unique ones `ux_...`; full-text and fuzzy helper tables are `fts_<name>`. SQL functions the ORM registers keep plain names (`fuzzy_ratio`, `fuzzy_partial`, `fuzzy_token_set`, `fuzzy_wratio`).
- **Registry.** The three-letter codes are unique and listed in one table in the ORM descriptors (and in the list below). A new table picks a free code; a code is never reused or changed.
- **Lint test.** Every column starts with the code of its table; no table or column name is an SQLite keyword (checked with `sqlite3_keyword_check`) and none collides with another case-insensitively; every foreign key column ends in an existing column name.
- **What is not a name in this sense:** values (scope `game`, option names such as `ui.start_tab`, property keys such as `work.source`) stay lower-case strings; they are data, not identifiers.
- Documents may say "the system table" or "a game's title" in prose; code spans always give the physical name.

**Register of tables and codes**

| Table | Code | Table | Code | Table | Code |
|---|---|---|---|---|---|
| `tbl_meta` | `met` | `tbl_migration` | `mig` | `tbl_prop` | `prp` |
| `tbl_job_item` | `job` | `tbl_gui_option` | `opt` | `tbl_gui_secret` | `sct` |
| `tbl_root` | `rot` | `tbl_system` | `sys` | `tbl_work` | `wrk` |
| `tbl_game` | `gam` | `tbl_game_title` | `gtt` | `tbl_game_file` | `gfl` |
| `tbl_file_hash` | `fhs` | `tbl_file_path_history` | `fph` | `tbl_game_candidate` | `gcd` |
| `tbl_game_field` | `gfd` | `tbl_game_ref` | `grf` | `tbl_game_media` | `gmd` |
| `tbl_game_edit` | `ged` | `tbl_list` | `lst` | `tbl_list_entry` | `lse` |
| `tbl_source_part` | `spt` | `tbl_source_field` | `sfl` | | |
| `tbl_group` | `grp` | `tbl_group_file` | `gpf` | `tbl_source_priority` | `spr` |

- Types: only `INTEGER`, `TEXT`, `REAL`. Booleans are `INTEGER` 0 or 1 or `NULL`. Times are Unix seconds in UTC (the MiSTer may have a wrong clock until the network sets it, so a time is data to show and to order by, never something a decision rests on). JSON is stored as `TEXT`.
- Ids: a 16-digit hex `TEXT` for things the user's data hangs on, derived from what they are (a game: system and ROM id, CURATION.md, 3.2), never random; `INTEGER PRIMARY KEY` for plain rows (their order is the order of insertion).
- The ORM always names its columns (`INSERT INTO t (a, b)`, `SELECT a, b`), never `SELECT *`, so an old binary that does not know a new column keeps working on a newer file.
- Indexes are an optimization and no data. They may be added, and replaced by one under a new name (the old one may then be dropped). Tables and columns are never dropped.
- Unused fields stay and are listed in the register at the end of section 5.

### The data model

Revision 12. `──<` reads "one to many". Columns and comments, and the model as an ER diagram: CURATION.md, 3.4; the statements: `src/device/db/Migrations.cpp`. Tables marked `*` exist but nothing writes them yet; `+` marks what is planned ("From Issue #12" below).

```
  tbl_system                 tbl_work
  ----------                 --------
  sys_key (PK)               wrk_id (PK)
  sys_name                   wrk_created_at
  sys_group                      |
      |                          |
      +------------< tbl_game >--+
                     --------
                     gam_id (PK)
                     gam_sys_key, gam_wrk_id
                     gam_media_key, gam_created_at
                        |
                        +--< tbl_game_title      every name of the game
                        |      gtt_seq, gtt_source, gtt_region
                        |      gtt_title, gtt_title_key
                        |
                        +--< tbl_game_file >-------------------- tbl_root
                        |      gfl_rot_id, gfl_path              rot_id (PK)
                        |      gfl_region          <- region     rot_probe
                        |      gfl_sort, gfl_state, gfl_release, gfl_revision
                        |      gfl_size_bytes
                        |         |
                        |         +--< tbl_file_hash             fhs_algo, fhs_value   (rom: size-crc32)
                        |         +--< tbl_file_path_history     fph_rot_id, fph_path, fph_until_at
                        |         +--< tbl_game_candidate        gcd_rot_id, gcd_path, gcd_reason
                        |         +--< tbl_prop (file) +         role, label, disc, side, region
                        |
                        +--< tbl_source_part *     spt_source, spt_status, spt_fetched_at, spt_ref
                        +--< tbl_source_field *    sfl_field, sfl_seq, sfl_source, sfl_region, sfl_value
                        +--< tbl_game_media *      gmd_kind, gmd_seq, gmd_source, gmd_region,
                        |                          gmd_source_url, gmd_path, gmd_chosen
                        +--< tbl_game_field *      gfd_field, gfd_value          (the user's corrections, they win)
                        +--< tbl_game_ref *        grf_source, grf_ref
                        +--< tbl_game_edit *       ged_field, ged_old_value, ged_new_value, ged_actor
                        |
                        +--< tbl_list_entry >------------------- tbl_list
                               lse_gam_id, lse_sys_key           lst_id (PK)
                               lse_rot_id, lse_path, lse_name    lst_kind, lst_name


  tbl_source_priority *     spr_kind, spr_source, spr_priority, spr_enabled      (the user's order of the sources, per kind of data)


  Arcade groups (plain file lists)          Generic tables (no fixed relations: a row names its owner as text)
  --------------------------------          ------------------------------------------------------------------
  tbl_group ──< tbl_group_file              tbl_prop          prp_scope, prp_owner, prp_name, prp_value
    grp_catalogue    gpf_grp_key            tbl_gui_option    opt_name, opt_text_value, opt_json_value
    grp_name         gpf_sort               tbl_gui_secret    sct_name, sct_text_value, sct_json_value
    grp_key          gpf_rot_id             tbl_job_item      job_name, job_key, job_state, job_done_at
    grp_count        gpf_path               tbl_meta          met_name, met_value, met_updated_at
                                            tbl_migration     mig_id, mig_applied_at, mig_app_version, mig_note
```

What `tbl_prop` holds for the tables above:

| Scope (owner) | Names |
|---|---|
| `root` (`rot_id`) | `path` |
| `system` (`sys_key`) | `core`, `dir`, `root_id`, `count`, `disc_based`, `sort` (its place in the last game list; none: it left the list) |
| `list` (`lst_id`) | `icon` |
| `skip_folder` (`sys_key`) | one per folder left out of the GUI, the name is its path below the system's folder (CURATION.md, U22) |
| `game` (`gam_id`) | `preferred_file`, `preferred_system`, `preferred_title` (the version choice) |
| `version` (system name) | a version choice whose file no game list knows |
| `file` (`gfl_id`), planned | `role`, `label`, `disc`, `side` |
| `part` (`<gam_id>/<source>`), planned | `match`, `platform` |

### From Issue #12, second round (2026-12-29)

All use cases with their proposals and calls are in CURATION.md, part 12. What the new ones mean for the data:

- **One new table**, `tbl_source_priority` (the owner's wish, 2026-12-30): the order of the sources per kind of data, with a priority as a column. The kind is part of the key, because each kind has its own order and a key cannot be changed later. No rows means the default order. A step that only adds: existing databases are upgraded in place.

```sql
CREATE TABLE IF NOT EXISTS tbl_source_priority (
    spr_kind     TEXT,      -- 'title', 'boxart', 'screenshot', 'video', 'description', 'facts', 'rating'
    spr_source   TEXT,      -- 'file', 'libretro', 'launchbox', 'screenscraper', 'thegamesdb', 'catalog'
    spr_priority INTEGER,   -- 1 is asked first
    spr_enabled  INTEGER,   -- 0: not asked for this kind
    PRIMARY KEY (spr_kind, spr_source)
) WITHOUT ROWID;
```

- **No change of a key.** One reference per game and source is enough (the requester's answer), so the keys of `tbl_game_ref` and `tbl_source_part` stay.
- **New options** in `tbl_gui_option`: `region_order`, `language`, `art.region_from`. The names of the systems follow the region order and are not stored.
- **New properties** in `tbl_prop`: scope `file` (`role`, `label`, `disc`, `side`), scope `part` (`platform`).
- **Rule:** the properties of a file are removed with its row. `gfl_id` is a plain row number that can be given out again, and a new file must not take over the old one's values.
- **Grouping.** Games with the same title are kept apart by a split by hand (owner, 2026-12-30), and the scan joins a new file only when exactly one entry has its title. Separately open: the scan joins files by system and title alone and so differs from the GUI's game list (CURATION.md, 12.7).

### Keys and indexes

- **No length limit like MySQL's.** SQLite has no maximum for an indexed key (the only limit is `SQLITE_MAX_LENGTH`, 1 GB by default). Long keys cost speed, not correctness: an index entry larger than about a quarter of a page (about 1 KB at the default page size of 4,096 bytes) is spilled to overflow pages, and every lookup then reads more. So the rule is practical:
  **an indexed or primary-key column holds a short identifier, never prose.**
- **What we index:** ids (16 hex digits), hash values (`fp1:...`, `crc32:...`, at most 64 characters), source and field names (at most 32), and paths relative to a root. Paths are the longest: they are limited by the file system (exFAT and FAT32 paths stay far below 1 KB in practice), and `tbl_game_file(gfl_rot_id, gfl_path)` is the one index on them. A test inserts the 50,000 games
  of the size estimate and checks the lookup times, and a lint test fails when a descriptor marks a column as indexed that is named like a text field (`value`, `title`, `overview`, `name` of a game).
- **Hex ids as `TEXT` are fine.** 16 characters compare as fast as a number at this size. A `TEXT PRIMARY KEY` on an ordinary table makes SQLite keep a second, automatic index next to the row storage; that costs about 25 bytes per row and is accepted for readability in the API and logs. (A 64-bit random `INTEGER` would be smaller; it is not worth the loss of readable ids.)
- **`WITHOUT ROWID` only for narrow tables.** A table whose rows are short (under about 200 bytes) and whose key is composite (`tbl_file_hash`, `tbl_job_item`) is created `WITHOUT ROWID`: the row is stored in the key's own tree and there is no duplicate index. Tables with long values (`tbl_source_field`, `tbl_game_field`, `tbl_prop`) stay ordinary tables. This is a choice made when the table is created and cannot be changed later, so it is part of the schema review.
- **Collation.** The default `BINARY` everywhere. Ids and hashes are written in lower case, so equality is exact. Case-insensitive search on names is done on a normalized key the code stores or computes, not by a collation on the column (a collation cannot be changed later).
- **Page size** is set when the file is created (the default 4,096 bytes, a multiple of the card's erase block is not needed), so it is part of the first migration and never changed afterwards.

## 5. The column test and the generic tables

**The column test.** A table gets a column only when (a) it is part of the primary key, or (b) the code looks rows up, joins or sorts by it, or (c) every row has it and every read of that table needs it. Everything else is a **property**: a row `(prp_scope, prp_owner, prp_name, prp_value)` in the generic table `tbl_prop`, or, for
settings, a row in `tbl_gui_option`. A property that turns out to matter later gets a column then (a new migration); the old rows stay readable. So a table never has "a few more columns just in case".

```sql
CREATE TABLE IF NOT EXISTS tbl_meta (
    met_name       TEXT PRIMARY KEY,
    met_value      TEXT,
    met_updated_at INTEGER
);

CREATE TABLE IF NOT EXISTS tbl_migration (
    mig_id          TEXT PRIMARY KEY,      -- '0001_initial'
    mig_applied_at  INTEGER,
    mig_app_version TEXT,
    mig_note        TEXT
);

-- Every setting of the GUI. Exactly one of opt_text_value and opt_json_value is set.
CREATE TABLE IF NOT EXISTS tbl_gui_option (
    opt_id         INTEGER PRIMARY KEY,
    opt_name       TEXT,                   -- 'ui.start_tab'
    opt_text_value TEXT,                   -- a plain value ('home', '1', '600'), or NULL
    opt_json_value TEXT                    -- a JSON object, or NULL
);
CREATE UNIQUE INDEX IF NOT EXISTS ux_gui_option_by_name ON tbl_gui_option (opt_name);

-- Keys, passwords and tokens: the same shape as tbl_gui_option, kept apart so a backup or an export can leave the whole table out.
CREATE TABLE IF NOT EXISTS tbl_gui_secret (
    sct_id         INTEGER PRIMARY KEY,
    sct_name       TEXT,                   -- 'tgdb.api_key', 'screenscraper.password', 'api.token'
    sct_text_value TEXT,
    sct_json_value TEXT
);
CREATE UNIQUE INDEX IF NOT EXISTS ux_gui_secret_by_name ON tbl_gui_secret (sct_name);

-- Anything that has no column, for any owner.
CREATE TABLE IF NOT EXISTS tbl_prop (
    prp_scope TEXT,                        -- 'game', 'file', 'system', 'list', 'part', ...
    prp_owner TEXT,
    prp_name  TEXT,
    prp_value TEXT,
    PRIMARY KEY (prp_scope, prp_owner, prp_name)
);

-- State of resumable jobs (a scrape run): one row per finished item.
CREATE TABLE IF NOT EXISTS tbl_job_item (
    job_name    TEXT,
    job_key     TEXT,
    job_state   TEXT,
    job_done_at INTEGER,
    PRIMARY KEY (job_name, job_key)
) WITHOUT ROWID;
```

`tbl_meta` holds, among others: `schema.created_by` (app version), `backup.last_change_seq`, `import.<task>` (a time, when a wizard task finished, and its report), `job.<name>` (progress of resumable jobs).

Tables of the features (games, files, references, overrides, lists) are described where the feature is: [CURATION.md](CURATION.md), section 3.

### Register of unused fields

None yet. Entries are added as `table.column, last used by release x.y, reason`.

## 6. The data access layer (ORM)

**The rule (12): the application never writes or contains SQL.** Application here means everything outside `src/device/db/`: the app, the framework, the host, the bridge, the API handlers and every other class of `src/device/`. They use repositories and plain structures. Only the ORM
layer includes `sqlite3.h` or holds an SQL string, and its public headers expose no SQLite type.

**Enforced, not hoped for:** (1) the public headers of `db/` contain no `sqlite3` types; (2) a lint test (run by `make check`) fails on `sqlite3`, `SELECT `, `INSERT `, `UPDATE `, `DELETE FROM`, `CREATE TABLE` and `PRAGMA` in any source file outside `src/device/db/` and its tests; (3) review.

### What the ORM is

A small, explicit layer, written for this project and not a general framework. It does five jobs: it opens and configures the connections, maps rows to C++ structures and back, builds only safe statements, runs all writes through the write queue, and holds the migrations. It has **no** lazy loading, no automatic relations (no hidden
extra queries), no schema generation from classes, no migration generation, no dynamic query text. Everything it does can be read in the code.

### Layers

| Layer | Contents | Visible outside? |
|---|---|---|
| **Connection** | Opens the file, sets the pragmas, a statement cache per connection (each statement prepared once), retry on `SQLITE_BUSY`, maps errors | no |
| **Table descriptors** | One declaration per table: the entity structure and a list of its columns (name, type, pointer to the member), the primary key. Written once, used by every generic operation | the entity structures |
| **Operations** | `get(key)`, `find(predicates, order, limit)`, `upsert`, `upsertMany`, `remove`, `count`, `stream(predicates, callback)` for large reads without copying (the 50,000 games at start) | yes, through repositories |
| **Repositories** | One per area (`Options`, `Secrets`, `Games`, `Files`, `Lists`, `SourceData`, `UserData`, `Jobs`), in domain words: `filesOfGame(id)`, `gamesOfSystem(key)`, `setOverride(gameId, field, value)`. Joins and aggregates are **named queries** inside the repository | yes: this is what the application calls |
| **Reader and Writer scopes** | `db.read([&](Reader &r){...})` and `db.write(Kind::Soon, [&](Writer &w){...})`. A Reader has no write operations (a different type, so it cannot compile). A Writer exists only inside the write queue's transaction, with the kind of DATABASE.md section 8 | yes |
| **Migrations** | The frozen SQL of section 7 | no |

### Safety properties

- **Values are always bound parameters.** No value is ever concatenated into SQL text. The ORM has no function that takes SQL text from a caller.
- **Identifiers come only from the descriptors** (compile-time constants). A table or column name is never built from input, so there is no injection path even for field names the API receives (`PATCH ... {"field": ...}` is a value in `tbl_game_field.gfd_field`, not a column).
- **NULL is explicit.** A nullable column is an optional value in the structure (the project builds as `gnu++14`: a small own `Opt<T>` unless the toolchain is raised to C++17), never a magic empty string.
- **Named columns, never `SELECT *`**, so a newer file with more columns reads fine.
- **Errors are values** (`DbResult`, with a code and a message for the log), never exceptions across the layer boundary. A failed commit is handled by the write queue (retry and back-off of section 8); the caller sees "queued" or "failed".
- **One transaction per Writer scope**, never nested, never opened by feature code. A feature cannot write outside the queue, so rule 7 holds by the shape of the API.
- **Reads never block the GUI thread longer than a query on an index**; a large read (`stream`) runs on a worker.

### Options in the ORM

`Options` is the repository for `tbl_gui_option` (and `Secrets` for `tbl_gui_secret`, with the same interface). A setting is stored in **exactly one** of two columns:

| Column | Holds | Used for |
|---|---|---|
| `text_value` | one plain string | scalars: `ui.start_tab` = `home`, `tgdb.enabled` = `1`, `screensaver.seconds` = `600` |
| `json_value` | **a JSON object, never another JSON type** | structured values: for example an order with switched-off entries, `{"order":["a","b"],"disabled":[]}` |

- Either-or: a write that sets one clears the other, so a name never holds both. A read takes `text_value` when it is not `NULL`, otherwise `json_value`. A row with both set (damaged by hand) reads as `text_value` and is logged once; a row with neither reads as "no value": the default.
- Typed access in code: `getString(name, default)`, `getBool`, `getInt`, `getReal`, `getJson(name)` (returns a parsed object, using the project's `JsonValue`), `setString`, `setBool`, `setInt`, `setJson`. `setJson` refuses anything that is not a JSON object (and text that does not parse) and returns an error.
- **When to use which:** one value that is read and changed on its own is a text value and its own row. A value that is read and written as one unit and has parts or a list (an order of sources, a set of things edited together) is a JSON object. Things that are looked up or toggled one by one by key stay separate rows
  (`hidden_system.snes` = `1`), not one JSON object.
- A **registry of the known options** lives in code: name, type (text or json), default, area (screen, library, services, system), a one-line description. A screen and the API read the same list. Unknown names in the table are kept and ignored (a newer release may have written them).
- A missing row is the default. A fresh install has no rows, and a new option needs no migration, as with `preferences.txt` today ("one line per value that differs from its default").
- The option names are `area.name` in lower case, with an optional third part for a key: `ui.start_tab`, `tgdb.enabled`, `hidden_system.snes`, `core.snes`.
- Options are cached in memory by the repository and refreshed when `data_version` changes, so reading a setting in the render path costs a map lookup.

### Table descriptors and the schema

A descriptor is the **current model**; the migration is the **frozen history**. They are separate on purpose: a migration never changes after release, a descriptor grows with the code. A test migrates an empty file to the latest schema and checks that every column of every descriptor exists with a compatible type (`PRAGMA table_info`, inside the ORM
tests). A column that is in the file but not in a descriptor is allowed (it belongs to a newer or older release).

### Testing the ORM

- Unit tests on an in-memory database: every operation, every repository method, round trips with hostile strings (quotes, semicolons, `--`, very long text, Unicode, empty strings versus `NULL`), the either-or rule of options, `setJson` with a non-object.
- The lint test of rule 12, the lint test of rule 11 (no `BLOB`), the descriptor-versus-schema test.
- Speed: loading 50,000 games with `stream` and writing 1,000 rows with `upsertMany` stay inside a budget on the host and are measured on the device.

## 7. Migration framework

- **A migration** has an id (`0001_initial`, `0002_...`, strictly increasing, never reused or edited after a release) and either a list of SQL steps or a code step. They are compiled in, in one list inside the ORM (`src/device/db/Migrations.cpp`). It is the only place besides the ORM's own statements where SQL text exists.
- **A migration is frozen when it ships.** Until the release that contains it, it may be edited during development (development databases are recreated). From the release on, a test holds the SHA-256 of its text in a list (`tests/fixtures/db/released.sha`) and fails when it changes. So the first schema can be refined on a prototype with real data before it is released, and never after.
- **Allowed:** `CREATE TABLE IF NOT EXISTS`, `CREATE INDEX IF NOT EXISTS` (also `UNIQUE` as an index), `ALTER TABLE ... ADD COLUMN <code>_<name> <type>` (nullable, no default needed, no constraints, never `BLOB`), inserts into `tbl_meta`.
  **Not allowed:** `DROP`, `RENAME`, `ALTER ... DROP/RENAME`, `NOT NULL`, `CHECK`, `REFERENCES`, a column `UNIQUE`, `BLOB`, `DELETE` or `UPDATE` of existing user data.
- **Code steps (data backfills)** may fill new `NULL`s, but only as optional, idempotent, resumable jobs that keep their progress in `tbl_meta` and `tbl_job_item`, run in the background, paced, and never block start-up. The program works with `NULL` while a job has not finished.
- **Running them:** at start, before anything else opens the file, those with a number above the file's schema version (below), in order, each in its own transaction, each recorded in `tbl_migration` and counted into the schema version in the same transaction. Before the first pending one the runner takes a backup copy (`pats.pre-<id>.db`, the last three are kept). A failing migration is rolled back and leaves the file as it was; the GUI then says so
  in its status and runs without the features that need the new tables (no retry loop). A migration that needs more than a moment (rare) shows a splash with a bar.
- **Older binary, newer file:** it opens the file, uses the tables and columns it knows, ignores the rest, logs once that the file is newer, and never writes `tbl_migration` or the schema version.
- **Additive is not always compatible.** A migration that changes what existing rows mean, or adds a relation a writer has to keep up, raises `meta schema.min_writer`. A binary below it does not write the database: it uses its fallback and says so. Built: every release with the database obeys it.
- **Newer binary, older file:** the migrations above the file's version run. Nothing else is needed, no table is refilled.
- **Enforced by tests, not by care:** a lint test reads the SQL of every migration and fails on the forbidden words; a fixture test keeps a database file of each released schema in `tests/fixtures/db/`, migrates it to the current one and compares every row of every old table with the original. Adding a migration means adding the
  fixture of the schema before it.
- Schema migrations are separate from the **wizard's imports** of section 11, which happen once per task.

### Schema version

- **One whole number** that says how far the file's schema is: the number of the last migration applied (`0001_initial` is 1, `0002_registry` is 2). Numbers are consecutive, without gaps, and never reused; a lint test checks this. There is no second numbering and no major or minor part.
- **In the file** it is `PRAGMA user_version`: part of the file header, readable before any table exists, and 0 in a new file. The ORM sets it in the same transaction as the migration's steps and its `tbl_migration` row, so the three cannot disagree. `tbl_migration` stays the history (when, by which app version).
- **In the binary** it is the number of the last migration compiled in. It is not written by hand: it comes from the list in `Migrations.cpp`.
- **Comparing them** decides what happens at start: file lower, the missing migrations run; equal, nothing; file higher, a newer release wrote it, and it is used as described below, within `schema.min_writer`.
- **Only the schema counts.** A deferred index build, a data backfill and a wizard import keep their own state in `tbl_meta` and do not change the version.
- **Visible:** the start-up log names both numbers, and `GET /gui` reports them (`schema`, `schemaSupported`). A backup carries its version in its header, so a restore knows which migrations it needs.

| Version | Migration | Adds |
|---|---|---|
| 1 | `0001_initial` | meta, migrations, options, secrets, properties, jobs |
| 2 | `0002_game_list` | roots, systems, Arcade groups, the game files of each list |
| 3 | `0003_lists` | favorites, recently played, playlists |

The game identity of [CURATION.md](CURATION.md) (3.4) is not part of these: it gets its own migration when it is built.

### Long-running steps and indexes

An index on a table that already holds rows has to read every row and sort the keys: for 100,000 rows or more on the DE10-Nano's two 800 MHz cores and an SD card that is seconds to minutes, and it holds the write lock for the whole time. Such a step must never freeze the interface (rule 13).

- **Three classes of step**, declared in the migration (a step without a declaration is `instant`, and a lint test checks the declared class against the SQL):

| Class | What | Where it runs |
|---|---|---|
| `instant` | `CREATE TABLE`, `ADD COLUMN` (a metadata change, no matter how big the table), a small insert, **an index on a table created in the same migration** (it is empty) | at start, synchronously, in milliseconds |
| `deferred` | an index on a table that already has rows; a data backfill | in the background after start, on a worker, by the **index job** (below) |
| `blocking` | a step that the next screen cannot work without and that has no fallback | only as a wizard task with a progress page; none is planned, and the lint test requires a reason in the migration |

- **Indexes only make queries faster, never change an answer.** So a new index on a filled table is **registered, not built, by the migration** (`meta.index.<name>` = `pending`). Code that uses it works without it (a slower query, or the feature says it is preparing) until the job has built it and set `ready`.
  An index that is needed for correctness (a unique index) is created together with its table, when it is empty.
- **Indexes belong to their table's migration.** The first migration of a table creates its indexes while the table is empty. A later index on a filled table is the exception and a deferred step. Bulk loads (the first library read, the wizard's imports) fill the table and **then** build the indexes registered for it, which is much faster than keeping them up to date row by
  row; the page shows that as its own row ("Preparing lookups").
- **The index job** runs on its own connection and thread, only when the GUI has been idle for a few seconds, one index at a time, and not while a game is being started. It builds with `CREATE INDEX IF NOT EXISTS`; the ORM installs a progress handler that reports elapsed time and the estimate, and honours a stop request.
  - **Quitting never waits for it:** a stop request aborts the statement, SQLite rolls it back, the entry stays `pending`, and the job starts again at the next start. A power cut does the same (WAL).
  - **Writers wait, readers do not.** While the job holds the write lock, other writers (the queue, the API service) wait; reads continue. The write queue holds its statements in memory and does not count the wait as a failure; the API answers writes with `503 database_busy` and a `Retry-After`.
  - **Space:** the job first checks that the free space on the card is at least three times the estimated size of the index (index plus log); if not, it postpones and the status says so.
  - **Estimate:** the row count (read once) times a measured cost per row, calibrated on the device, shown as a bar with an honest "about"; a long step says it is long.
- **Where it is seen:** a long step that the user has to wait for (the first library read) is a row on the wizard's working page with its bar. A background job is a line in Settings, System, Database and in `GET /gui` (`indexing`, with the names and the progress); no dialog, no blocking.
- **The GUI thread never calls the database.** It reads in-memory structures that a worker fills, and it queues writes. This is checked by a test with a deliberately slow migration step and a slow index: the frame loop must keep running at its normal rate and answer input.

## 8. Writing: batches

The SD card is the thing to protect (the premises in `AGENTS.md`).

- **All writes go through one write queue**, reachable only as a `Writer` scope of the ORM. Code never opens its own transaction in an input handler or a render path. The queue applies its statements together in one transaction on its worker thread. The in-memory structure of a feature is updated at once, so screens see the change immediately; the database is
  the storage behind it.
- **Three kinds, chosen by the caller:**

| Kind | Used for | Commit | What a power cut can cost |
|---|---|---|---|
| `user` | an explicit edit through the API (overrides, references, a chosen cover, forget a file) | at the end of the request, one transaction per request, so a batch call of 50 games is one commit, with `synchronous=FULL` | nothing (the call answers after the synced commit) |
| `soon` | options, favorites, playlists, history | 5 s after the first change; further changes in that window join it | at most the last 5 s |
| `bulk` | scan results, hashes, scrape results, resumable jobs | after 30 s, or 500 statements, or 1 MB of data, whichever comes first | at most 30 s of work, which a job repeats |

- **Operations of several rows** (move, merge, split, forget, a batch entry) are one transaction each, so no half of them can exist.
- **Flush points for all kinds:** when the GUI ends or restarts, on `SIGTERM` and `SIGINT`, before a game or core is launched (the MiSTer is often switched off while a game runs), before a backup, before a migration. A running index build is stopped, not waited for (section 7).
- **Checkpoints:** the log is merged into the file when it passes 4 MB, when nothing was written for 60 s and the log is not empty, at exit and before a backup. Not after every commit.
- **Budget:** everything but `user` causes at most one commit per 5 s on average. The queue counts commits and rows, a test asserts the budget with a simulated scan and scrape, and the count is part of the debug status. **An unchanged library writes nothing** (the scan writes only differences).
- **A failed commit** (card full, I/O error): the statements stay queued, the retry waits 5 s, then 30 s, then 5 min, and stops after five tries with a message in the status. No tight retry loops (a crash and retry loop is what kills a card). Reads keep working.

## 9. Backups

**Built (2026-12-27), `db/Backup.cpp`:** the daily copy, the copies before a migration, rotation, the check of every copy, the repair at start. Differences from the design below:

- "Changed since the last backup" compares `meta change.seq` (raised by every commit that changed a row) with the same value in the newest copy.
- The GUI makes the daily copy when it has had no input for 10 s and no job runs. No copy while the clock reads before 2026.
- A migration runs even when its copy could not be made (the steps only add).
- The check at start runs once per boot. What happened is in the debug log, not yet on a screen.
- Not built: the snapshot in the GUI backup, the state in `GET /gui`, the copies before a wizard task or a bulk curation run.

- **What:** a consistent snapshot made with `VACUUM INTO` a file in RAM (a complete, compact copy, safe while the database is in use), then `PRAGMA integrity_check` there, then copied to the card in 1 MB writes under a `.tmp` name and renamed. The card waits for every write: SQLite writing the copy there itself took 10.8 s and 6500 write requests for 9 MB, this takes about 2 s and 100 to 220 (measured 2026-12-30). The file on the card is not checked again. A copy that fails the check is deleted and reported. (The statement lives in the ORM, like every other.)
- **When:** at most once a day, at the first quiet moment after a start or after midnight, and only if the database changed since the last backup (`meta.backup.last_change_seq`). Also before every migration (`pats.pre-<id>.db`), before a wizard task changes anything, and before a bulk curation run (the API call that starts it). Never while a game is being started or a
  disc backup runs.
- **Where:** `mister-pat/db/backups/pats-YYYYMMDD.db`. Kept: the last 7 daily, the last 4 weekly (the newest of each week), the last 3 pre-migration copies; older ones are deleted by the same job.
- **A copy on each USB drive** (built 2026-12-30, on by default, Settings, System, Database backups on USB): the same job puts the newest daily and the newest pre-migration copy into `<drive>/mister-pat-backups/database/` where they are missing, and keeps the same number there. A file that is there is never written over, so the copies of an earlier card stay until they age out. A backup on the same card protects against mistakes and bad migrations, a second place against a dead card. There is no restore in the GUI yet: the file is copied back by hand.
- **Included in the GUI backup** (`/gui/backup`, Settings, System, Back up GUI settings) as one snapshot, taken the same way, with `tbl_gui_secret` emptied unless keys are asked for. **Restore** replaces the file while the GUI has it closed (the restore call asks the GUI to restart); the migrations then bring an older file up to date.
- **Automatic repair:** at start, `PRAGMA quick_check`. On failure the file is renamed `pats.corrupt-<date>.db` (kept, never deleted by the program), the newest backup that passes the check is restored, and the status says what happened and how much time lies between the backup and now.
- **Visible in the API:** `GET /gui` reports the date of the last backup, its size, the number of backups, the schema version and the state of the database (`ok`, `repaired`, `migration_pending`, `migration_failed`, `unavailable`).
- Pictures are not in the backup file (rule 11); the GUI backup's archive carries the user's chosen files (`tbl_game_media` paths under `mister-pat/`) next to it.

**Integrity.** With no constraints in the schema (rule 3), the ORM keeps the relations: unique indexes where a value has to be unique, one transaction per operation, and a consistency check (orphaned rows, a game without a scan title or work, two rows for one file) that runs with the daily backup and reports what it finds. It deletes no user data.

**For the user.** Before the database becomes the default, a page says where the persistent data is, what is a cache that can be rebuilt and what was made by the user, how to take a consistent copy (the GUI backup, or a file from `db/backups/`, never a plain copy of the open `pats.db`) and how to restore it (GUI and API service closed).

## 10. What happens to each file

The inventory of what `mister-pat/` holds today, and where it goes. Items marked "check" are confirmed against the code when the wizard is built.

| Kind | Files | Goes to | Why |
|---|---|---|---|
| **Options** | `preferences.txt`, `hidden-systems.txt`, `core-associations.txt`, `systems.conf`, `api-port.txt`, `developer-mode`, the settings in `api.txt` and `kiosk.txt` (check) | `tbl_gui_option` | settings are rows |
| **Secrets** | `thegamesdb-settings.ini` (the key), `screenscraper-fr-settings.ini`, `retroachievements/account.txt`, `retroachievements/api-key.txt`, the API token, the kiosk PIN (check) | `tbl_gui_secret` | one table to leave out of exports |
| **User data** | `favorites.txt`, `history.txt`, `playlists/*`, `version-choice.txt`, `controller-history.tsv` (check) | `tbl_list`, `tbl_list_entry`, `tbl_prop` (CURATION.md, section 3) | looked up by game, shared by two processes |
| **Source data** | `game-info/<key>.txt`, the ScreenScraper answers in `screenscraper/` | `tbl_source_part` and `tbl_source_field` | one store for all sources, read per game |
| **The library inventory** | `gamesdb/` (roots, catalog, the lists of systems and Arcade groups) | `tbl_root`, `tbl_system`, `tbl_game`, `tbl_game_file`, `tbl_source_field` (source `scan`) | the registry gives every game an identity (CURATION.md); built by the first library read, not converted |
| **Caches** | `romids.tsv`, `scrape-index/`, `boxart-index.tsv`, `boxart-misses.tsv`, `arcade-check.tsv`, `cache/core-check.tsv`, `version-groups/` | the cache database (section 3) | had again from the card or a cheap download |
| **Pictures and media** | covers and backgrounds in the systems' `media` folders, `game-screenshots/`, videos, `icons/`, `tab-icons/`, `fonts/` | stay files (rule 11) | binary content; the database stores paths |
| **Downloads and programs** | `cacert.pem`, `cache/core-manifest.zip`, `retroachievements/cores/`, `uploads/`, `*.part`, `MiSTer_gui`, `mister-gui`, `mister-pats-gui.so` | stay files | binary or downloaded content |
| **Logs** | `logs/` | stay files | append-only text |
| **Belongs to the MiSTer** | `MiSTer.ini` and its copies (`mister-ini-backups/`, `ini-before.ini`, `ini-pending`, `ini-reverted`), `bios-backup/`, `tools/` | stay files | the MiSTer's own format, or a user's files |

`retroachievements/profile.json` is a cached answer of a web service and stays a file unless it is needed per game (check).

### Settings, keys and the RetroAchievements login (built, milestone 2)

| Was | In the database |
|---|---|
| `preferences.txt` | options `ui.<name>`, the file's names in snake case (`showGamesTab` is `ui.show_games_tab`) |
| `hidden-systems.txt` | options `hidden_system.<name>` |
| `folder-tabs.txt` (the folder row of the Games tab) | options `folder_tab.chosen.<system>`, `folder_tab.hidden.<system>/<folder>` |
| `core-associations.txt` | options `core.<system>` |
| `thegamesdb-settings.ini`, `screenscraper-fr-settings.ini` | secrets `tgdb.api_key`, `screenscraper.<KEY>` |
| `api.txt` | secret `api.token`, options `api.port`, `api.control`, `api.manage`, `api.mcp` |
| `api-port.txt` | option `api_port.saved` |
| `kiosk.txt` | secret `kiosk.pin` |
| `systems.conf` | options `system_slot.<system>` |
| `retroachievements.cfg`, `api-key.txt` | secrets `ra.user`, `ra.password`, `ra.api_key` |
| `account.txt` | options `ra.account.*` |
| `profile.json` | property `ra` / `profile` / `summary` |

- The stores keep their parsers (`SettingsText.h` makes the lines from the rows), so validation and defaults are the same on both sides.
- **Fallback:** `storage::settings()` returns null when the database is not in use (the library update is pending), cannot be opened or has not taken the settings over; the store then uses its file. A failed write goes to the file.
- **Edits by hand** of the key files and of `retroachievements.cfg` still count: what the file said last is remembered (`seen.*`), and when it says something else, the file wins. The config file stays because the RA Main reads it (`hardcore` lives only there).
- The import is its own step (`import.settings`, `import.retroachievements`) and silent: no new wizard row (the 240 line page holds four).
- The settings backup writes the files from the database; a restore is taken over (`db/restored`).
- Database backups hold the keys and the password, as the card holds the files they came from.
- **The four files a user may edit by hand** (`api.txt`, `api-port.txt`, `kiosk.txt`, `systems.conf`; `KeptFile.h`): their owners read and write the same text, which `Storage.cpp` keeps as rows. A file that is created, edited, `touch`ed or removed by hand is taken over at the next read. Switching the API or Kiosk mode off also removes the file.
- **Forgotten PIN** with the database in use: `rm kiosk.txt` when there is one, else `touch kiosk.txt` (an empty file is off); the same for `api.txt`. `docs/KIOSK.md` and the help page must say so before the database becomes the default.
- Not moved: the saved achievements per game, `developer-mode`. The `use-sqlite` file of 0.10.16 to 0.10.20 is not read any more.
- **A newer revision** sets the older file aside (`pats.db.rev<N>`). Before that, what the user has in it is written out to the flat files (game list, lists, settings, keys, the hand-edited files), and the files as they were are kept once in `db/flat-before-upgrade/`. The wizard then takes the library over again.
- The ROM ids already read are in the cache database (section 3); without them the files are read again.

## 11. The wizard

The wizard is one GUI flow with a list of **tasks**. Each task knows how to detect that it has work (`needed()`), do it (`run(progress)`), and check the result (`verify()`). At start the GUI runs the wizard if any task is needed; with nothing to do it never appears. A fresh install (no files) creates the database silently and goes on
to the first-run guide. Later schema migrations (section 7) are silent.

| Task | In the release of | Needed when | What it does |
|---|---|---|---|
| **Read the library** | the registry (CURATION.md, stage 1) | the registry is empty | Runs the library scan into the database (the same code path as every later scan), then builds the registered indexes (a row "Preparing lookups" with its own bar). Takes as long as "Build game list" takes today plus the index time; the page says so and shows the progress per system. The old `gamesdb/` files are moved to `db/legacy/` afterwards |
| **Move to the database** | the wizard release (CURATION.md, stage 3) | flat files of section 10 exist | Options, secrets, favorites, playlists, history, version choice, misses and source data (below) |

**Pages** (the existing wizard component: the button in the title row, A on it, Start as the quick confirm; the wording is final at build time):

| # | Page | Content | Button |
|---|---|---|---|
| 1 | **Overview** | Rows of what will be done, each with its count: Library (the drives found), Settings, Keys and accounts, Favorites, Playlists, Recently played, Game information. One line of text: that the old files are kept | `[>] Start (A)` |
| 2 | **Working** | The same rows, each turning into a check mark with its result ("1,204 games"), a bar for the long ones (the library read, the game information: thousands of small files). No input is needed; says how long it takes | none; at the end `[>] Next (A)` |
| 3 | **Done** | The rows with counts, and what was skipped (a damaged line is counted and listed in the log, as the loaders do today). A hint that the old files were moved to `db/legacy/` | `[check] Proceed (Start)` |

All three pages work in Full HD, CRT 480p and CRT 240p: rows with an icon, a short name and a count (on 240 lines the count moves under the name); no function is dropped. Mockups for the three modes come before the code.

**"Move to the database", in order, and why it is safe:**

1. Copies every file that is going to move into `mister-pat/db/legacy-backup/<date>/` (a full copy; the originals are not touched yet).
2. Builds the database as `pats.db.migrating`: creates the schema, reads each file with the same tolerant parser the old loader used, inserts in batches through the ORM. A damaged line is skipped and counted. Favorites, playlists and history entries find their game through the registry by (root, path); an entry whose file is not found (a drive that is
   not plugged in) is kept with its path and gets its game later, when the scan sees the file. Source data in `game-info/<key>.txt` finds its game by trying the key of the game's group title and of each of its files' names; data that finds no game is kept in the legacy copy and counted in the report.
3. Verifies: reads the counts back and compares them with what the parsers returned (every kind, and for options every name). A difference stops here.
4. Renames the file to `pats.db` and writes `meta.import.<task>`.
5. Moves the originals into `mister-pat/db/legacy/<date>/` (a move on the same card, nothing is deleted). The step list is recorded in `tbl_meta`, so a power cut in the middle is finished at the next start, silently.

**Power cut or error before step 4:** `pats.db` (as it was) is unchanged and the originals are untouched, the wizard starts again. After step 4 the database is the truth.

**Nothing is deleted** by the wizard or by any update. A button in Settings, System, Database ("Delete the old files", with the size, behind a confirm) is the only way they go. A script `tools/restore-flatfiles.sh` puts the legacy files back for someone who goes back to an older release (that release does not see changes made after the move; the release notes say so).

**The API service.** Only the GUI runs the wizard, because only it has a screen. If the service starts while a task is pending (the GUI has not been run since the update), the endpoints that need the database answer `503 migration_pending` (or `library_reading`), and `GET /gui` says so. A headless user can start the same tasks without the wizard with
`POST /gui/database/migrate` (needs "Allow control"); it runs the same functions with progress on the event stream.

**Tests:** a fixture directory of every flat file of the last release (real examples, including damaged lines and the odd cases the loaders handle), imported, then every value compared; a power-cut test at each of the five steps; a run on a copy of the owner's real `mister-pat/` (read only on the device, then the copy on the host).

## 12. Roadmap

Matches the stages of [CURATION.md](CURATION.md), section 7.

| Phase | What | Releasable |
|---|---|---|
| 1 | The ORM, the SQLite pin, migrations, write queue, backups, the lint tests, spike S0 on the device (stage 0) | with phase 2 |
| 2 | The registry: the library inventory in the database, the scan writing differences, the first library read, hashes, reconcile (stage 1); then overrides and the API on top (stage 2). Options, lists and source data still use their flat files in this phase | yes |
| 3 | The wizard task "Move to the database": options, secrets, lists, misses, source data; the old stores are removed from the code (stage 3) | yes: the release in which the flat files go |
| later | Rebuildable caches in the database if measuring shows a benefit (open decision 3) | optional |

Each store keeps its public interface (`Favorites`, `History`, `Playlists`, `Preferences`, ...) when it moves, so screens and the API do not change; only the inside does.

## 13. Tests

- The ORM tests of section 6, the lint tests (no SQL outside `db/`, no `BLOB`), the migration lint and fixture tests of section 7, run in `make check` like the other host tests.
- Access layer: open, migrate from nothing, migrate again (nothing happens), a failing migration rolls back, an older binary's statements on a newer file (a column it does not know), a damaged file is repaired from a backup.
- Write queue: batching windows of the three kinds, flush points, the budget test, an unchanged scan writes nothing, failure and back-off with a full disk (a small loop device or a failing file layer).
- Backup: the snapshot is consistent while another thread writes, rotation keeps the right files, nothing is made when nothing changed, the export without secrets has none.
- Two processes: one writes in a loop, the other reads; `data_version` changes are noticed (host test with two processes, then the spike on the device).
- The wizard tests of section 11.
- Long steps: a deliberately slow migration step and a slow index build on a large table; the frame loop keeps its rate, input is answered, quitting during the build returns at once and the next start resumes, the write queue holds its statements and flushes afterwards, the API answers `503 database_busy`.
- Memory: resident size of the GUI and the API service with a database of the expected size, against the budgets.

## 14. Open decisions

Recommendation first.

1. **WAL on the card (spike S0).** WAL is used: two processes and one power cut passed on the device (DB-MEASUREMENTS.md); fallbacks (a) and (b) in section 3 remain if damage shows up.
2. **Backup on the USB drive on by default?** Decided (owner, 2026-12-30): on by default, a switch in Settings -> System.
3. **Rebuildable caches.** Decided (owner, 2026-12-30): a second database for caches (section 3, "The cache database"), not the library's.
4. **Keep writing `thegamesdb-settings.ini`?** Only if another tool reads it (check). Otherwise the key lives in `tbl_gui_secret` and the file is only read by the wizard.
5. **The old files after the wizard:** moved to `db/legacy/` and kept until the user deletes them. The alternative, deleting them after some releases, is a later decision.
6. **Backup retention:** 7 daily, 4 weekly, 3 pre-migration as above; smaller if the file turns out large.
7. **Growth without deletion:** rule 5 forbids removing tables and columns, not rows. Tables that grow (an edit log, source data) get a bounded policy in code (a fixed number of rows per game and field, replaced in place), never a cleanup of user data.
8. **`tbl_prop` with the same two columns as options (`prp_text_value`, `prp_json_value`)?** Recommendation: not now. A property is a string; a structured value can be a JSON text in it, and a migration can add `json_value` later, because it only adds a column.
9. **The C++ standard.** The project builds as `gnu++14`. The ORM uses a small own `Opt<T>`; raising the toolchain to C++17 (`std::optional`, `std::string_view`) would simplify it. Decide when the ORM is written.
10. **Descriptors by hand or generated?** By hand (a few dozen tables, each a short list), checked against the schema by a test. Code generation would add a build step for little gain.
11. **Where is the line between "instant" and "deferred"?** Recommendation: every index on a table that existed before the migration is deferred, whatever its size; the only synchronous index is one on a fresh table. Simple to check by lint.
12. **Calibration of the estimate.** Measure `CREATE INDEX` on 100,000 rows on the device once (spike S0 adds it) and store the cost per row as a constant.
13. **Derived structures and rule 5.** An FTS5 table is derived: it holds no data that exists nowhere else and is rebuilt with `INSERT INTO t(t) VALUES('rebuild')`. Rule 5 forbids removing tables. Recommendation: an explicit exemption for derived search structures, so a changed tokenizer or normalization can replace one (the new table under a new name, the old one dropped after the rebuild), and so backup copies can leave them out and a restore rebuilds them in the background. Without the exemption the old table stays forever. Needs the owner's yes before FTS5 is used.
14. **Memory between runs.** Page cache only, a snapshot of the built lists in `/dev/shm`, or a process that holds the database (section 3, "Keeping the data in memory between runs")? Recommendation: measure first (M12 in DB-MEASUREMENTS.md), take the snapshot only if the first list takes more than one second warm, and keep a holder process as the last resort.
