# RetroAchievements

Since 0.9.2 the GUI works with [RetroAchievements](https://retroachievements.org): it starts games with the
RetroAchievements cores, keeps the account and the cores, and shows your profile and the achievements of a game. Everything
that tracks the game itself is done by the MiSTer program that ships with the GUI (see "The MiSTer Main" below).
The Classic GUI has none of this; it stays as it was.

## What it needs

- A RetroAchievements account (free) and the RetroAchievements cores. The cores are made by odelot
  ([odelot/&lt;System&gt;_MiSTer](https://github.com/odelot)); the GUI installs and updates them for you.
- The MiSTer program of this release (`MiSTer_gui`). An older one cannot track achievements; Settings says so
  ("Needs an update") and offers the update.
- For the Profile tab and the achievements of a game: your own **Web API key** (below).

## Settings → RetroAchievements

| Row | What it does |
| --- | --- |
| **MiSTer Main** | Tells whether the running MiSTer program can track achievements: *Ready*, *Restart to use it*, *Needs an update*. A opens the update. |
| **RetroAchievements** (switch) | With it on, games start with the RetroAchievements core of their system when there is one. |
| **Account** | Sign in with your user name and password. One request to RetroAchievements; only when it accepts, the name and password are written to `/media/fat/retroachievements.cfg`, which the MiSTer program reads. |
| **Sign out** | Removes the name and password from that file and forgets the account. |
| **Hardcore** | Off = softcore: cheats, save states and rewind are allowed, achievements count as softcore points. On = hardcore: cheats and save states are switched off in the cores that can enforce it, achievements count as hardcore points. Applies from the next game start. |
| **Web API key** | Your key for the Profile tab and the achievements list (below). |
| **Cores** | Checks and installs the RetroAchievements cores: one request per core, every download is verified against the checksum GitHub reports, a core without one is not installed. They live in `mister-pat/retroachievements/cores/`. |

The password is stored in plain text in `retroachievements.cfg`, because that is how the MiSTer program reads it. It is never logged
and never put on a command line. Keep that file out of screenshots and backups you share.

### The Web API key

The key is not your password and **cannot be obtained with your user name and password**: the sign-in only returns a token for
playing, which RetroAchievements does not accept as a key. Copy it from retroachievements.org → Settings → Keys. Typing it with the
controller keyboard is easy to get wrong; the GUI checks the key right after you save it and says whether it was accepted. From a
computer, `tools/ra-set-key.sh` puts it on the MiSTer over SSH.

The key is kept in `mister-pat/retroachievements/api-key.txt` (plain text, never in a log).

## API

`GET /api/v1/profile` (MCP: `get_profile`) returns the account and what the Profile tab shows; `…/games/{system}/{game}/achievements` the
achievements of one game. Both carry `imageUrl`s on RetroAchievements' media server, and both need the menu GUI on screen ([API.md](API.md)).

## Profile tab

The far-left tab (also the controller's Home button) while RetroAchievements is on and you are signed in. It shows your name and
your points (hardcore and softcore), and one list with its detail:

- **Left:** your recently played games as tiles, each with its cover, how many achievements you have ("2 / 30") and a progress bar.
  The first tile (a trophy) is **Latest**.
- **Right:** the full set of the focused game, as in Game options: **Achieved** on top, **Not achieved** below, with badges,
  points and dates. For *Latest achievements* it shows the ones you earned last, across games.

The D-pad moves over the tiles; the set of a game is asked for once the focus has rested on it for a moment. A goes into the
set to scroll it, B (or Left) goes back. Y refreshes. The set comes by the game's RetroAchievements id, so it works for every system
you have played with RetroAchievements on, disc systems included. The set of each game is kept on the card (see the files below), so it shows at once, also
after a restart and without the network, and the page says nothing about loading unless you press Refresh. The profile answer is kept on the card and asked for again only after ten
minutes or on Y. When the network comes up after the GUI (it can take half a minute after power-on), a profile that could not load
is asked for once by itself.

## Achievements of a game

Game options (Select) show **Achievements x/y** for the games RetroAchievements knows. A opens the list: **Achieved** on top,
**Not achieved** below, with badges, points and dates. A game RetroAchievements has no set for shows *None for this game*; when
the lookup fails, *Could not check*.

How the game is found: the GUI hashes the ROM the way RetroAchievements does and looks the hash up. This is done for SNES, NES,
Mega Drive, Game Boy / Color, GBA, Master System and Game Gear. Other systems show no row. It needs RetroAchievements on, a Web API
key and a signed-in account. Pictures (badges, game icons, your profile picture) come from RetroAchievements' media server and are
kept in `mister-pat/retroachievements/images/`.

## The MiSTer Main (`MiSTer_gui`)

Achievements are tracked by the MiSTer program, not by the GUI: it maps the core's RAM, runs the rcheevos rules, talks to
RetroAchievements and draws the popups. Stock MiSTer has no such code. This project therefore ships **odelot's RetroAchievements
fork of Main_MiSTer**, brought up to date with upstream and carrying our patches (`patches/*.patch`), as the one
`MiSTer_gui`. For cores without RetroAchievements it behaves like the stock program.

**The shipped program is pinned.** The exact binary that was tested is in the repository (`third_party/main/MiSTer_gui`), with
`third_party/main/main.pin` recording its checksum, the fork and upstream commits it was built from and the checksum of our patch.
Releases and `tools/dev/deploy.sh` use only that file. A new upstream Main_MiSTer is never picked up by itself, so a new upstream release
cannot break a release that was tested here. See `third_party/main/README.md` for how a new one is adopted.

Updates bring the Main with them: the in-GUI updater, `tools/install-update.sh` and Settings → System → **MiSTer Main** install the
Main of the newest release (checksum verified, the old one kept as `MiSTer_gui.previous`, one atomic replace). A new Main starts
working at the next core load, because the program restarts itself then.

## Credits

RetroAchievements (the service), [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT, the rules engine), and odelot for the
Main_MiSTer fork and the cores. Both programs are GPL-3.0; the sources are the pinned commits named in `main.pin`.

## Files and settings

| File | Content |
| --- | --- |
| `/media/fat/retroachievements.cfg` | Read by the MiSTer program: `username`, `password`, `hardcore`. The GUI changes only these lines. |
| `mister-pat/retroachievements/account.txt` | The account the GUI remembers (name, points). |
| `mister-pat/retroachievements/api-key.txt` | The Web API key. |
| `mister-pat/retroachievements/profile.json` | The last profile answer. |
| `mister-pat/retroachievements/games/<user>-<id>.json` | The full achievement set of a game (Profile page, Game options), per account. Shown at once, also after a restart and without the network; asked for again only when older than ten minutes, and a refresh that fails keeps what is shown. At most 120 files, the oldest go. |
| `mister-pat/retroachievements/cores/`, `cores.tsv` | Installed cores and their versions. |
| `mister-pat/retroachievements/images/` | Badges, icons and the profile picture. |
| `retroAchievements=1` in the GUI settings | The switch. |

## Testing

There is no RetroAchievements test account or sandbox. Tests use a real account in softcore, or none: the host runner has a
sample service (`make -C src/app run ARGS="--tab settings --set retroachievements.account=..."`), and the parsers and file
handling have host tests (`make -C tests`).

## Open

- Hardcore and the other cores are only as complete as the cores themselves: Mega CD, PC Engine CD and 32X are wired but not
  validated by odelot; NeoGeo, Atari 2600/7800 and Saturn count as casual.
- PlayStation games have the achievements row for `.cue`, `.iso` and `.bin` images. The hash is rcheevos' one: the boot program named in
  `SYSTEM.CNF`, only its sectors are read. `.chd` images, the other disc systems, N64 and Arcade have no row.
- The images folder has no size limit yet.
