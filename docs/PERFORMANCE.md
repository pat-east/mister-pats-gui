# Performance

All numbers measured on real hardware (DE10-Nano, dual-core Cortex-A9 @ 800 MHz, no GPU,
framebuffer 1920×1080 × 32 bpp). Target: **smooth 30 fps at native 1080p**, i.e. ≤ 33 ms
per frame.

## 0.10.13 Start-up time (measured 2026-12-23)

The question behind it: how long until the GUI is usable after a cold boot, and after a game, when the GUI comes back. The log
(`logs/debug.log`) has `boot:` lines since 0.10.13, so each start can be read off it. Times below are from the test MiSTer
(43 systems, 14 706 games, 108 202 cover names, USB drive, SD card, API on).

**Where the time goes** (a start of our process, version 0.10.13):

| Step | Time |
| --- | --- |
| Open the framebuffer, the controllers, the disc drive; read preferences and the list of icon files | well under a second |
| Splash: wait for the USB drives to settle (fixed) | 1.0 s |
| Splash task: load the game database (`library`) | 0.33 to 0.37 s |
| Splash task: group the versions of a game (`version groups`) | 1.05 to 1.10 s |
| Splash task: load the cover index (`cover index`, 108 202 names) | 2.17 to 2.20 s |
| Favorites, history, API start, update state, open the GUI | the rest, roughly 0.5 to 1 s (the total minus the steps above) |
| **From `starting mister-gui` to `run: entering frame loop`** | **5 to 6 s** |

- The GUI is on screen at kernel uptime 13.0 to 13.1 s after a cold boot. Roughly 7 s of that (13 s minus our 5 to 6 s) is Linux, the FPGA and Main starting
  before our process exists; the GUI cannot change that part.
- When the GUI comes back after a game, the same 4 to 5 s apply (older logs: `starting mister-gui` to `entering frame loop` 4 s on
  0.10.8 and 0.10.9, 5 to 6 s on 0.10.13, which has more games and a bigger cover index). The time from the exit until `starting
  mister-gui` is not in the log and was not measured.
- A second process, the API service, loads the whole library again about 9 s after the start (the second `loaded:` line in the
  log). It runs after the GUI is up, but it shares the two cores with it.

**The console icons are not part of it.** An option "Load system artworks on boot" was built and measured: the splash does not wait for
the icons of the Systems tab at all when the GUI starts (it waits only when the screen is opened from somewhere else than the start). The icons
are decoded on a worker thread after the first frame; with the option On they were ready 4.9 s after the frame loop began, with Off
they were not preloaded. The GUI was on screen at kernel uptime 13.0 s (On) and 13.1 s (Off): no difference. The option was removed.

**What would save time, in order** (none of it is done yet):

1. The cover index (2.2 s) could be read after the first frame on a worker thread. Covers and tiles would come as it arrives; the
   tiles without covers have to look right in all three display modes.
2. The version groups (1.1 s) are needed for the game lists, not for Home; they could be built when the first list asks.
3. The fixed 1.0 s wait for the drives could end as soon as the drives answer.
4. The API service could wait until the GUI is up (or read the library from the GUI's file) instead of parsing it a second time.

Together they would bring the 5 to 6 s down to about 2 s. The 1 s wait and the groups are the cheapest to change.

## 0.7.0 List rendering

List view no longer requests or draws the selected game's background artwork. The selected
cover is centered in its panel, and a missing cover falls back to the game title. List rows are
repainted as their focus changes; the right-hand panel is refreshed when its selected game's
content changes. This avoids rebuilding static list text on every frame. These are implementation
changes; no new frame-time measurements are recorded here.

## 0.6.3 idle redraw and artwork reload investigation

During a quiet Games-tab session with a library of 11,606 games, the MiSTer log recorded four
full-screen redraws around startup and tab entry, then no further full redraws in the captured
idle period. The visible covers nevertheless restarted their reveal. Logged image-pointer
replacements, combined with the cache retry path, identified the cause: after loading a valid
JPEG/PNG fallback, the cache retried the absent preferred BMP every 90 frames. Each retry
decoded and installed the same fallback again, replacing the image used by the tiles.

The 0.6.3 source now treats a successful fallback as a stable cache result. Failed image loads
can still be retried, and explicit artwork invalidation can still refresh a game's images. This
fix prevents the observed repeated image replacement and animation restart. At the time of the
0.6.3 release, the source had been built but this correction had not yet been verified on the
MiSTer. The four startup redraws were observed in that log; this does not establish that every
screen or startup path is free of later redraws.

## 0.4.0 implementation and measurement status

The detailed frame and icon benchmarks below are historical measurements. The 0.4.0 build:

- lets Settings → Show box art disable cover and background requests across browsing screens;
- loads system icons during the splash: one second to 25%, then one icon per frame through
  the remaining 75%; it prefers 163×163 opaque BMPs and falls back to PNGs;
- stores five view-sized BMP box-art variants (Home 178×178, Arcade 148×148, Grid 245×245,
  Boxart small 128×128, List detail up to 689×624), preserving aspect ratio and keeping
  legacy JPEG/PNG files as fallbacks when a BMP is missing;
- sends cover decoding to one lazy worker with at most 32 queued requests; the decoded
  cache is capped at 400 entries and 48 MiB (raised from 120 and 32 MiB in 0.9.4), and completed images enter it on the app
  thread. The focused image is prioritized, queued requests are discarded after each
  frame, and in-flight decoding is allowed to finish safely;
- computes the scraper ETA from whole-run elapsed time and the displayed progress counts:
  `remaining = elapsed × (total - done) / done`, displayed as an approximate completion
  clock time in the MiSTer's time zone;
- stops automatic relaunch after a fatal error, displays a crash screen requesting a manual
  reboot, and writes `logs/crash.log` when possible. Local builds retain debug symbols.

A 11,502-entry Prepare box art run completed on the MiSTer. The user reports improved
browsing and good to very good menu responsiveness, especially with box art hidden. The ETA
shown during that run changed but was not a useful prediction. The new whole-run formula was
deployed after that run, so it has no full-run accuracy measurement yet. There is also no new
cold/warm frame-time comparison for the current BMP and worker path. The earlier icon
benchmark compared 300×300 PNG with 160×160 BMP; it
does not measure the current 163×163 no-resize path or isolate file format from resolution.
The user approved the 0.4.0 menu feel on the MiSTer. The historical idle measurements below
were 7.8 ms/frame for Systems and 13.3 ms/frame for Games, versus 38.1 and 39.6 ms with
full redraw. They do not establish 30 fps during animation, scrolling, asynchronous image
arrival or a cold cache. The earlier first-visit Systems improvement was a completed database
change, rather than new 0.4.0 work.

## 0.4.0 user observations and responsiveness checks

On 2026-10-08, the tab underline animation was reported smooth on Home and on Systems once
its graphics had loaded. Favorites, Arcade, Games and Settings still showed a noticeable
slowdown. This is an observation, not a diagnosis: artwork visibility and cold versus warm
assets should be recorded when repeating it. On 2026-10-09, a Prepare box art run over
11,502 entries completed and the user approved the overall 0.4.0 feel. The updated ETA was
deployed only after that run.

The following matrix is for ordinary device use. The final column records how a screen feels
with box art shown or hidden; it does not assume the cause of a delay.

| # | Action | What to notice | Observation |
| --- | --- | --- | --- |
| 1 | Switch between each pair of tabs | Underline smoothness; delay until the new screen responds | |
| 2 | Open Systems the first time after launch | Delay before tiles appear; whether the screen is immediately usable | |
| 3 | Open a system with a small library | Time from confirm to first usable game screen | |
| 4 | Open a large system, then repeat | Time to first entries; whether the second visit differs | |
| 5 | Scroll through already-seen games | Focus movement and animation while artwork is cached | |
| 6 | Scroll into games whose artwork has not been seen this session | Stalls, placeholders and delay until cover art appears | |
| 7 | Use L2/R2 for a distant letter jump | Delay before focus and the destination list settle | |
| 8 | Open Home with recent games and favorites | Initial tile appearance and response while rows populate | |
| 9 | Open Arcade games and browse the configured view | Delay to first entries and response while navigating | |
| 10 | Choose Build game database, confirm the warning, then wait for progress | Previously reported: several seconds of apparent stillness. Recheck the gap to first visible progress and whether controls respond | |
| 11 | Choose Reload library and confirm | Time until visible feedback and first progress; any pause before it | |
| 12 | Choose Prepare box art | Time until visible feedback and first progress; whether the screen remains alive | |
| 13 | Open Manage systems or Manage Arcade | Time until the list or table appears and can be navigated | |
| 14 | Toggle Show box art off, browse, then turn it on again | Difference in tab switching, scrolling and screen entry; any layout change | |

For each observation, note the screen, whether the library or artwork is accessed for the
first time, and whether the pause happens before feedback, before the first progress update,
or during ongoing work. The library-build example needs the time from confirming the warning
to the first progress display; total scan duration does not describe that initial dead time.

## 0.4.0 threading decisions and further device checks

Earlier attempts to put the tab underline animation or splash icon loading in their own
threads caused GUI exits on the MiSTer and were removed. The underline, framebuffer and
splash icon loading remain on the app thread. The cover worker is a separate design for image
decoding only, introduced after crash handling and the static pthread-link fix.

The worker starts lazily on the first cover request. The app thread queues paths, adopts
completed images at the start of a frame, owns cache entries and draws them. The worker never
draws or mutates the cache. Queued requests made obsolete by a tab switch or letter jump are
discarded; an image already being decoded finishes safely. The queue and cache bounds stop a
10,000-entry library from creating 10,000 pending images. Failed reads can be retried later.
If worker startup fails, synchronous loading remains available.

JPEG/PNG fallback keeps older libraries usable while BMP variants are generated, including
after an interrupted Prepare box art run. An existing but invalid BMP is a separate case:
file existence alone does not prove that decoding will succeed.

- Repeat rapid tab switching, A-to-Z letter jumps, directional input and immediate returns
  between Home, Favorites, Systems, Arcade, Games and Settings on a 10,000+ entry library.
  Watch for stale art, flicker, memory growth, long pauses and crashes.
- Repeat with Show box art off and on, with cold and warm image caches. Record which tabs
  fall below 30 fps and whether the underline remains smooth.
- Check missing BMP variants, legacy PNG/JPEG-only covers, covers arriving after a canceled
  preparation run, and incomplete or corrupt BMP files.
- Check the first visible feedback for Build game database, Reload library and Prepare box
  art. Record the interval from confirmation to first progress.
- Check the whole-run ETA on a subsequent long preparation run. The 11,502-entry run finished
  before this ETA version was deployed.
- Record active on-device frame times, RAM use and storage behavior. Compare with
  `--full-redraw` where useful; the target remains smooth 30 fps at native 1080p (33 ms/frame).

## Measurement Method

The application ships with its own instrumentation, so that nothing has to be guessed:

```sh
mister-gui --tab systems --frames 30 --no-grab --stats
```

It sums up four phases and reports the mean per frame:

| Phase | What happens in it |
| --- | --- |
| `background` | Full-surface gradient across the entire canvas |
| `chrome` | Header and footer (clock, tabs, network, key hints) |
| `screen` | The active screen, i.e. tiles, lists, box art |
| `present` | Transferring the canvas into the framebuffer |

Coarse measurement of the total time from the outside:

```sh
S=$(date +%s%N); mister-gui --tab systems --frames 30 --no-grab >/dev/null; E=$(date +%s%N)
echo $(( (E-S)/30000000 )) ms/Frame
```

Careful: the loop waits up to 33 ms per frame for input. The external measurement includes
that wait, the phase measurement does not.

## Starting Point

First working version, systems grid with 12 tiles:

| Phase | ms/frame |
| --- | --- |
| background | 12.2 |
| chrome | 1.7 |
| **screen** | **137.4** |
| present | 13.8 |
| **Total** | **≈ 165 ms (6 fps)** |

That is roughly 11 ms per tile. Unusable.

## What Made the Tiles So Expensive

The shadow was implemented as a stack of semi-transparent rounded rectangles. With a spread
of `px(14)` that meant 14 layers, each covering the **full** tile area, each going through
the alpha-blend path. With 12 tiles that added up to several million blend operations per
frame.

Three fixes, all following the principle "touch fewer pixels":

1. **Layer count capped at 4**, regardless of the spread. Every layer costs a full pass, and
   beyond four layers the visual result barely improves.
2. **Shadow only for the focused tile.** On a dark background the shadows of the remaining
   tiles are hardly perceptible anyway.
3. **Skip the occluded area.** The shadow was also painted *underneath* the tile that was
   subsequently drawn opaquely on top of it — pure waste. Now only the ring outside the tile
   body is touched.

Two more fixes addressing the same root cause:

4. **The border draws only the ring.** `strokeRoundedRect` previously tested the entire area
   pixel by pixel via a distance field, square root included, even though only a narrow ring
   can ever be covered.
5. **Opaque image pixels are written, not blended.** Box art is usually fully opaque; the
   blend path was redundant there.

## State After These Fixes

| Screen | background | chrome | screen | present | Total |
| --- | --- | --- | --- | --- | --- |
| Settings (7 rows) | 12.2 | 1.8 | ~1 | 13.7 | ≈ 29 ms |
| Systems (12 tiles) | 12.2 | 1.8 | 24.5 | 13.7 | ≈ 52 ms |
| Games, grid (box art) | 12.3 | 1.9 | 32.9 | 13.7 | ≈ 61 ms |

The screen portion has thus dropped by a factor of 5.6 (137 → 24.5 ms). But we are not at
the target yet.

## The Real Limit

`background` and `present` are content-independent and together account for
**≈ 26 ms per frame**:

- `background`: 1920 × 1080 pixels × 4 bytes = 8.3 MB written in 12.2 ms → **≈ 680 MB/s**
- `present`: the same 8.3 MB copied into the framebuffer in 13.7 ms → **≈ 605 MB/s**

That matches the documented DDR3 bandwidth of the scaler path (a good 1000 MB/s gross). So
we are **not compute-bound here, but bandwidth-bound**.

From this follows a hard conclusion: as long as every frame rebuilds the whole screen *and*
transfers it in full, the upper limit is about 38 fps — **with an empty screen**. Any content
comes off that budget. 30 fps is not reachable this way.

## Implemented: Dirty Rectangles

Built and measured on the device — the numbers are [further below](#measured-on-the-device).

Three building blocks:

1. **The background is prepared once.** `App` keeps a second canvas holding the finished
   gradient. Instead of redrawing it per frame (measured: 12.2 ms), it is only copied back
   where something new is about to be drawn.
2. **Every drawing operation reports its area.** `Canvas` maintains a short list of merged
   rectangles (at most twelve, adjacent ones get coalesced). The marking deliberately does
   **not** live in `blendPixel` — there it would cost more than the entire saving; instead
   the calling functions report their outlines once.
3. **Only what was reported gets transferred.** `Framebuffer::present(canvas, regions)`
   copies just the affected row segments.

On top of that, each screen decides for itself whether it draws incrementally
(`Screen::incremental()`). The systems screen already does: it remembers the focus values it
last painted along with the scroll position and redraws only those tiles whose focus actually
changed — including the neighbors that get covered by the growth and shadow of the moving
tile. If nothing changes, nothing is drawn at all.

The remaining screens report `false` and get their area reset as before. That way the
migration can be done one screen at a time without anything being broken in between.

**Fallback switch:** `--full-redraw` turns the whole thing off and paints every frame in full
again. Should rendering glitches show up tomorrow, this makes it possible to check
immediately whether they come from incremental drawing.

### Verified on the Development Machine

Incremental drawing fails on small details that are hard to spot on a TV: an area that is not
reported while drawing leaves stray old pixels behind. Because `Canvas` only depends on
`Color` and `Geometry`, it can be compiled and tested on the Mac — see [`tests/`](../tests/), run
with `make -C tests`.

The load-bearing guarantee is: *draw, then copy the reported area back from the background,
and the result must be exactly the initial state.* That is precisely what the test checks,
pixel by pixel, together with the merging of regions and the upper bound on the list.

In doing so, the test **found two real bugs** that I would otherwise only have noticed
through odd leftover pixels:

1. **`dropShadow` did not report its area.** I had removed the reporting from `blendPixel`
   because it is too expensive in the hot path, and forgot to add a replacement report in the
   shadow.
2. **The safety margin around a tile was too small at the bottom.** The shadow is offset
   downward and extends one and a half times its spread beyond the tile — my estimated margin
   was five pixels short. Rather than bumping the number, `Canvas::shadowBounds()` now
   exposes the actual extent, and `Tile::footprint()` derives the area from it. Nothing is
   guessed anymore.

For the games screen I deliberately chose a coarser granularity based on the same insight: a
focused tile grows beyond its row, so restoring row by row would leave residue in the
neighboring row. With three rows, "redraw the content area on every change, draw nothing when
idle" is provably correct and barely slower.

### Measured on the Device

60 frames while idle, using `--stats` against `--full-redraw`:

| Screen | Mode | background | chrome | screen | present | Total |
| --- | --- | --- | --- | --- | --- | --- |
| Systems | Dirty Rectangles | 0.3 | 4.3 | 0.7 | 2.5 | **7.8 ms** |
| Systems | full redraw | 19.6 | 1.5 | 2.7 | 14.3 | 38.1 ms |
| Games | Dirty Rectangles | 0.3 | 4.1 | 5.5 | 3.4 | **13.3 ms** |
| Games | full redraw | 18.7 | 1.6 | 6.9 | 12.4 | 39.6 ms |

Roughly **five times faster**, and at 7.8 ms the systems screen sits far below the 33 ms that
30 frames per second require. The two content-independent items have all but vanished: the
background from 19.6 to 0.3 ms, the transfer from 14.3 to 2.5 ms.

Two caveats about this measurement:

- It shows the **idle state**. During navigation the redraw of the moving tiles is added on
  top; that is not quantified yet, because it requires input.
- `chrome` has **gone up** from 1.5 to 4.3 ms, because header and footer are now restored
  from the background and redrawn every frame. That could be saved by touching them only on
  an actual change — the clock changes once a minute. At a total of 7.8 ms, though, this is
  not urgent.

## Original Plan: Dirty Rectangles

Console Mode renders smoothly at native 1080p on the same device. That is the proof that the
resolution is not the problem — rather, that you must not rebuild every frame from scratch.

The next step is therefore not micro-tuning but a change of strategy:

1. **Render the background once** and keep it in a buffer. Instead of a gradient per frame,
   only copy back the areas that were overdrawn.
2. **Transfer only changed areas.** The canvas maintains a list of damaged rectangles;
   `present` transfers only those row segments.
3. **Animations bound themselves.** A focus change affects two tiles, not the grid. As soon
   as the animation runs out, the damaged area drops to zero and the frame rate is determined
   solely by the input loop.

Expectation: near 0 ms of transfer while idle, and on a focus change two tile areas
(~300 × 250 px each) instead of 2.07 million pixels — about one fortieth.

## Further Approaches, If That Is Not Enough

- **Blit font glyphs as a whole.** `Font::draw` calls `blendPixel` per pixel, clip check
  included. A glyph could be blended row by row with a precomputed offset.
- **Drop the gradient in the background.** A solid fill is just as expensive as a gradient,
  because the cost is in the writing — but a cached background makes both irrelevant.
- **NEON for the blend loops.** The blend computes three multiplications and divisions by 255
  per pixel. Four pixels in parallel would be realistic.
- **Lower the internal resolution** (`fb_cmd0 8888 0 2` halves it, the FPGA scaler scales it
  back up). Explicitly the *last* resort — native 1080p is the goal.
- **Draw on a GPU in the FPGA.** Evaluated, not built: see [GPU.md](GPU.md).

## One-Time Costs: Decoding Images and Building Glyphs

The phase measurement averages over all frames and thereby swallows one-time costs. They can
be factored out, however, by taking a short and a long measurement (games grid, one piece of
box art):

| Run | screen ms/frame | screen total |
| --- | --- | --- |
| `--frames 2` | 53.0 | 106 ms |
| `--frames 30` | 31.2 | 936 ms |

From `2S + D = 106` and `30S + D = 936` it follows that the recurring cost is
**S ≈ 29.6 ms** and the one-time cost **D ≈ 47 ms**.

**So decoding and scaling a single piece of box art costs about 47 ms** (source: 512 × 364 px,
275 KB PNG). That is more than an entire frame at 30 fps.

The same holds for text: `chrome` costs 10 ms in the first frame and 1.7 ms afterwards. So
the glyph cache has to be filled once per font size, at a cost of roughly **18 ms**.

### Historical: a decode-budget bug before the artwork worker

The earlier `ImageCache::beginFrame(3)` permitted three decodes per frame. At 47 ms each,
that worked out to **as much as 140 ms in one frame** when scrolling into uncached tiles.
The 0.4.0 cover worker moves ordinary cover decoding off the render path; the synchronous
fallback still uses a time allowance checked between decodes.

### The Key Insight

The decode time depends on the **resolution of the source file**, not on the target size.
Shrinking a piece of box art to tile size after decoding saves nothing — the expensive part
has already happened. Smaller images can only be had through **smaller files on disk**.
This motivated the current five view-sized BMP variants. The older three-tier proposal
remains below as design history.

## Constraint: Do Not Overrun the Storage Device

The MiSTer's power supply for USB devices is tight — a well-known issue on the platform. Load
spikes can cause a drive to drop off the bus.

**Observed on the test device, four failures in one evening**, each at a load spike:

| Event | Trigger |
| --- | --- |
| 1 | FPGA reconfiguration by our own bitstream loader |
| 2 | Core switch via `load_core` (FPGA reconfiguration) |
| 3 | During normal operation, shortly after a core switch |
| 4 | **Startup of our GUI: 7192 games from 26 directories read in one go** |

Symptoms in the kernel log: `device descriptor read/64, error -110`, followed by
`unable to enumerate USB device`; later `FAT-fs: Directory bread(block …) failed` and
`Volume was not properly unmounted`.

Case 4 is the uncomfortable one for us: **that was our design, not the hardware.** The current
startup behavior is about the worst possible:

- `Library::load()` checks all 92 systems, each with its own directory scan
- `HomeScreen::refresh()` then reads in all games of all systems
- both immediately after boot, while drive and FPGA are drawing power anyway

### Solved: Console Mode's Cache

The decisive hint came from the observation that Console Mode runs without trouble on the same
device — and that our GUI runs without trouble too when started **after** ConsoleMode. The
difference is not the amount of data but **where it comes from**: at startup, Console Mode does
not scan the games volume, it reads its own index from the SD card.

`/media/fat/ConsoleMode/caches/usb_<volume-id>.txt`, 834 KB, 8856 lines, tab-separated:

```
ATARI 2600	Adventure (NA).a26	games/Atari2600/Adventure (NA).a26	0
```

System name, file name, volume-relative path. The system names are the same as in the section
files we read anyway — so the file fits our data model without any translation. `GameIndex`
reads it, and `Library` prefers it over any directory scan.

**Measured, with the storage device unmounted:**

| | Directory scan | Index from the SD card |
| --- | --- | --- |
| Time per frame while building | 555 ms | 82 ms |
| Accesses to the games volume | thousands | **none** |
| Works without the storage device mounted | no | **yes, all 8856 games** |

The last point is the most important: the UI is fully usable while the storage device is not
even present. It is only needed when a game is actually launched.

**Rule derived from this:** The application **never** scans the games volume on its own
initiative. `Library::setScanningAllowed()` is off by default; it is enabled exclusively by
"Rescan library" in the settings, i.e. by a deliberate decision of the user. Existence checks
on directories are skipped as well — box art paths are constructed, and a missing file costs
no more than a failed open.

### Rules Derived From This

1. **Read nothing at startup.** The UI appears first; data follows.
2. **Only start after a quiet period** — a few seconds after boot, once drive and FPGA have
   settled down.
3. **Read throttled instead of in one go.** One directory per time slice, not 26 back to back.
4. **Only read what is shown.** "All games" needs the first entries when it is opened, not
   7192.
5. **Index once, then read from the database** (see below). That replaces repeated directory
   scans with a single file.
6. **Never read blocking.** If a filesystem hangs, otherwise the whole UI hangs — on the test
   device, `ls /media/usb0` could not be terminated for minutes. File access belongs in a
   background thread.

Point 6 described the older synchronous cover-loading path. Ordinary cover requests now use
a background worker, although other filesystem operations still need responsiveness checks.

## Historical plan: Large Libraries

Two things determine responsiveness, and both scale with library size.

### What the version measured above got wrong

- `Library::gamesOf()` rescans the directory and sorts the result on **every** opening of a
  system. Nothing is retained between calls or across program starts.
- `Library::hasGames()` iterates over **all 92** systems at startup in order to filter the
  grid — 92 `opendir` passes before the first frame is up.
- On exFAT mounted with `sync,dirsync`, every directory access is expensive.
- There is still **no measurement with a large library**. At the time of measurement the test
  device only had the contents of `/media/fat` (12 systems), because the USB storage device
  had dropped out. This measurement has to be repeated once the library is reachable again —
  only then will we know the real startup times.

### Intended: Our Own Game Database

Instead of interrogating the filesystem, the inventory is indexed once and read from
afterwards:

- **Built in the background**, not at startup. The UI is up immediately and fills in.
- **One file per system** instead of one big one. Opening SNES loads only SNES.
- **Chunked loading while scrolling.** The file is held in fixed-size blocks (about 200
  entries); only a window is ever visible, and adjacent blocks are prefetched. The rest stays
  on disk.
- **Fixed record format**, so that the n-th entry is reachable without parsing everything
  before it — a prerequisite for jumping into the middle of a 10,000-entry list.
- **Change detection** via directory timestamps, so that only new additions get read in.

Open question: whether the database can be shared with Console Mode's `caches/` files. Its
`usb_*.txt` is 834 KB and looks like exactly this kind of index — that needs checking before
we invent a format of our own.

## Historical proposal: Three-Tier Image Quality

This was a proposal before the 0.4.0 implementation chose view-sized BMPs and one bounded
cover-loading worker. The dwell-time upgrades and cross-fade below are not implemented.

Goal: show something immediately, then sharpen it up unobtrusively — and never wait for an
image.

### Three Tiers on Disk

Alongside the original, two smaller versions are kept, generated while the database is being
built:

| Tier | Intended for | Rough target width |
| --- | --- | --- |
| Thumbnail | Grid, small box art, fast scrolling | ~160 px |
| Middle | Large box art, detail pane | ~480 px |
| Full | Original file, only when the image stays put | unchanged |

Since decode time depends on the source resolution, a thumbnail should be about an order of
magnitude cheaper than the measured 47 ms. That is to be verified, not believed.

### Timeline

Following the idea of letting quality grow in afterwards:

1. **0 to ~2 s:** Load and show the thumbnail. Until it is there, a placeholder stands in.
2. **From ~3 s** of dwell time: fetch Middle into memory in the background.
3. **~3 to ~5 s:** **Fade in** Middle over two seconds.
4. **From ~5 s:** Fetch Full and fade it in the same way.

If the focus leaves the image before that, the next tier is not loaded at all. Scrolling
through quickly therefore incurs thumbnail costs only.

### Overlay Instead of Swap

The core of the idea: the higher tier is drawn **on top of** the lower one and its opacity is
driven from 0 to 255, while the lower one stays in place. Because both show the same subject
in the same spot, you do not see a switch, only the image becoming sharper. A hard swap, by
contrast, would stand out as a flicker, especially with edges that differ because of the
scaling.

The prerequisite is that both tiers are placed **pixel-perfectly on top of each other** — i.e.
the same target rectangle from `fitAspect`, not one derived from the respective image size.
Otherwise the subject shifts during the fade, and that is exactly what you would notice.

To be tried out:

- Whether drawing two layers at once stays within budget — during the two seconds of
  cross-fade, every frame costs two image passes instead of one.
- Whether the cross-fade from thumbnail to Middle is even noticeable, or whether a jump is
  good enough. If so, we save ourselves the second layer.
- Whether one intermediate step is enough (thumbnail and Full only).

## Box-art directory lookups and tile focus (0.8.2)

**Directory lookups on exFAT.** A system's `media` folder can hold tens of thousands of files, and
exFAT finds a file by scanning the directory entry by entry. Measured on the MiSTer over SSH:
looking up one name that does not exist took about 79 ms in the Game Boy Advance folder (17,348
entries) and about 17 ms in the Nintendo 64 folder (2,069 entries); a lookup of a file that exists
costs about half of that the first time and little afterwards. The loader tried up to four names per
cover, so a cover without a prepared BMP cost several scans, and a favorites list spread over big
folders was slow. The fix is a directory index (`ArtworkIndex`): the file names of every media
folder are read once at startup, with a 50 ms pause between folders (16 folders and 76,948 names
took 3.3 s in the log), and again after a library reload. The loader asks the index first and
opens only files that exist. See [BOXART.md](BOXART.md).

**Tile focus.** A focused cover used to grow by 10 % and fade in over about 0.4 s: the picture was
scaled up on the CPU in every frame of the animation, a drop shadow added a full-tile alpha pass,
and about 13 frames repainted both tiles. Now a focused cover keeps its size, gets a 3 px border,
and focus switches in one frame, so a key press repaints two tiles once. Moving between games felt
clearly smoother when tried on the device; no frame timings were recorded for this change.

## Measurement Log

| Date | Change | Systems grid |
| --- | --- | --- |
| 2026-09-21 | First working version | 165 ms (6 fps) |
| 2026-09-21 | Shadow capped at 4 layers, focused tile only | 60 ms (17 fps) |
| 2026-09-21 | Shadow and border ring instead of full area, opaque image pixels written directly | 52 ms (19 fps) |
| 2026-09-22 | Dirty Rectangles, background cached | 7.8 ms while idle |

## PNG vs. 160 px BMP System Icons

Measured on the MiSTer with all **113 matching icon pairs**. The PNGs are 300×300; the
opaque BMPs are 160×160, 24-bit. The benchmark loads each source and scales it to the
201×201 Systems cache size. It then measures Canvas drawing separately, with 18 icons per
frame at the Systems tile's 163×163 draw size. Thus the load result includes both decoding
and scaling, while the render result excludes loading and framebuffer presentation.

Run it on the device with `make bench-icons`, copy `build/icon-bench` to the MiSTer, then run
`sync; echo 3 > /proc/sys/vm/drop_caches; /tmp/icon-bench`. The first pass alternates formats
after clearing the Linux page cache; the warm result uses five repeated page-cached passes.
The Canvas comparison runs three alternating batches per format (12 warm-up and 120 measured
frames per batch). The GUI remained running during these measurements, so scheduling
contention may affect the absolute timings slightly.

| Measurement | PNG 300×300 | BMP 160×160 | Difference |
| --- | ---: | ---: | ---: |
| Total asset size (113 files) | 2.76 MB | 8.68 MB | BMP is 3.14× larger |
| First alternating decode + scale | 2,894 ms | 2,929 ms | BMP 1.2% slower |
| Warm decode per icon | 9.266 ms | 1.854 ms | BMP 80.0% faster |
| Warm scale per icon to 201×201 | 14.416 ms | 18.882 ms | BMP 31.0% slower |
| Warm decode + scale per icon | 23.682 ms | 20.736 ms | BMP 12.4% faster |
| Canvas render, 18 icons per frame | 67.933 ms | 67.545 ms | BMP 0.6% faster |

A second run gave 2.7% less time for the first pass, 12.8% less time for warm decode+scale,
and 0.7% less time for Canvas drawing. The first-pass result changes sign between runs, so
there is **no demonstrated cold-load speedup**. The repeatable warm result is modest overall:
BMP decoding itself is much faster, but scaling the smaller 160 px source up to 201 px costs
more than scaling the 300 px PNG down. Asset storage also grows by about 5.9 MB.

The Canvas difference is within measurement noise and is not a meaningful rendering gain.
Removing source alpha blending alone does not make these draws faster; the current draw loop
still performs per-pixel coordinate mapping and clipping. That is a more promising place to
investigate for tab-switch/render performance. These numbers compare the two icon formats at
their actual source resolutions; they do not isolate format from resolution or image content.
