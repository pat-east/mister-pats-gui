# RomM: game info and covers from your own server

[RomM](https://github.com/rommapp/romm) is a self-hosted ROM manager. It scans a game collection and fetches facts, descriptions and
covers for it from IGDB, ScreenScraper, MobyGames and other providers. When you run your own RomM server, the GUI can use it as a
source next to libretro, LaunchBox, TheGamesDB and ScreenScraper.fr.

## What the user sees

- **Game info** (Settings → Game data → Game info) has RomM as a third choice next to libretro and LaunchBox. It reads developer,
  publisher, genre, year, players, rating and the description of every game RomM has. The result page shows how many systems and games
  were found on RomM.
- **Prepare box art** (Settings → Library) asks RomM for a cover first. Its result counts RomM's covers separately
  ("2 from RomM · 1 from TheGamesDB or ScreenScraper").
- RomM is muted in the Game info list until a server and a login are set up.

Because RomM is your own server, it has **priority over every other source** whenever it is set up and knows the game.

## Settings (Game data, section "RomM")

| Setting | Values | Default |
| --- | --- | --- |
| Status | the connection (read only); select it to test, for example "RomM 5.5.2 · alice" | |
| Server | the address you open RomM at in a browser, for example `http://192.168.1.20:8080` | empty |
| API token | a Client API Token (RomM 4 and later: Administration → Client API Tokens) with the scopes `platforms.read`, `roms.read`, `me.read` | empty |
| User name, Password | your RomM account, used only when no token is set; the password is shown as `********` | empty |

Without `http://` or `https://`, a home-network address gets `http://` and anything else `https://`. Saving tests the connection as soon
as a server and a login are there. An OIDC-only account needs a token.

## Settings file

The settings are stored in `/media/fat/mister-pat/romm-settings.ini`. The Settings page writes it, but it can also be created by hand,
for example over SSH or FTP:

```ini
# Your RomM server. ROMM_TOKEN is used when set, else ROMM_USER and ROMM_PASSWORD.
ROMM_URL="http://192.168.1.20:8080"
ROMM_TOKEN="rmm_..."
# ROMM_USER="alice"
# ROMM_PASSWORD="secret"
```

One `KEY=value` per line; quotes are optional, and lines starting with `#` or `;` are ignored. Set either `ROMM_TOKEN` or `ROMM_USER`
and `ROMM_PASSWORD`. The file is read when the GUI starts, so restart the GUI (or reboot) after editing it by hand.

## How it works

1. **Match by file name.** A game is matched by its file name, which is how RomM knows it: first the full name, then the name without its
   extension, so RomM's `Game (USA).zip` matches `Game (USA).sfc` on the card. Case does not matter. There is no title guessing.
   A **PC (486)** game is an MGL in a menu folder, which RomM does not see: it scans `games/AO486/media`. So it is matched by the folder
   its MGL mounts: `Dune II.mgl` with `path="media/dune 2/dune 2.vhd"` matches RomM's `dune 2`. MGLs that mount the same folder share its
   entry. The MGLs are read during Game info.
2. **Game info.** `GET /api/platforms`, then `GET /api/roms?platform_ids=<id>` page by page (250 at a time). Each RomM platform goes to the
   MiSTer system most of its matched files belong to, so a platform called `genesis` lands on MegaDrive. The results are stored per
   system (see Files). A run that stops part way keeps the platforms it read completely.
3. **Box art.** For a game without a cover, the cover path from the stored Game info is downloaded from the server. So box art uses RomM
   only for systems a Game info run with RomM has read. A cover RomM only has as a provider's link (IGDB) is fetched from there.
4. **Status test.** `GET /api/heartbeat` (the version, no login needed), then `GET /api/users/me` (the login and the user name).

## Order of the sources

- **Facts:** RomM, then ScreenScraper, then libretro and LaunchBox, then TheGamesDB. RomM's rating replaces the others' when it has one.
- **Description:** RomM, then ScreenScraper, then TheGamesDB.
- **Covers:** RomM, then libretro, then TheGamesDB, then ScreenScraper.fr. A cover that is there already is
  kept; Set different box art lists RomM's first, to change a single game's. A game RomM had no cover
  for is not asked again for 30 days (`boxart-misses.tsv`, source `romm`); a new Game info run with RomM makes it
  ask again, and so does Settings → Library → Missing box art when the last answer is more than 12 hours old.

## Request rules

Plain `http://` is accepted only for home-network addresses (private IP ranges, Tailscale, names without a dot, `.local`, `.lan` and
similar). Anything else must use `https://`, which is verified against the device's CA bundle; a self-signed certificate is not accepted.
Credentials are passed to curl on stdin, never on the command line or in the log. Redirects are not followed. Five failed cover requests
in a row, or a login that is no longer accepted, end RomM's part of a box art run.

## Files

| File | Content |
| --- | --- |
| `/media/fat/mister-pat/romm-settings.ini` | the server and login (`ROMM_URL`, `ROMM_TOKEN`, `ROMM_USER`, `ROMM_PASSWORD`) |
| `/media/fat/mister-pat/game-info-romm/<system>.tsv` | per system: file name, ROM id, cover path, description, developer, publisher, genre, year, players, rating |

The settings file is not part of the settings backup. The card is FAT-like, so file permissions do not protect it: anyone with SSH or
FTP access can read it. A read-only token is the safer choice.

## Code

| File | Role |
| --- | --- |
| `src/device/RommSettings.*` | The settings file and the address rules (`tests/romm_test.cpp`). |
| `src/device/RommClient.*` | The connection test and the request function. |
| `src/device/RommIndex.*` | The per-system file: reading RomM's answer, writing, finding a game by file name. |
| `src/device/RommPlatforms.h` | Which system a platform of the server is: by name, else by having most of its ROMs. |
| `src/device/RommImport.*` | The Game info part, on a worker thread. |
| `src/device/GameInfoJob.*`, `src/device/MediaScraper.*` | Game info runs RomM after libretro and LaunchBox; box art asks it first. |
| `src/host/bridge/AppLibraryAdapter.cpp` | Facts and description in the detail view and filters. |
| `src/app/settings/GameDataSettings.cpp`, `library/AccountFlow.cpp`, `library/GameInfoFlow.cpp` | The rows, entry pages and wizard choice. |

## Not built yet

Matching by title or hash.
