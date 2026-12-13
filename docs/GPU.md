# GPU rendering: evaluation and outline

Status (2026-12-06): **evaluation and outline specification only. Nothing is built, nothing is
decided.** The owner asked whether the GUI could draw through a GPU implemented in the MiSTer's FPGA
instead of on the CPU. This document collects what is known, compares the options and sketches what a
GPU renderer would have to look like, so that a later decision starts from facts.

Related: [PERFORMANCE.md](PERFORMANCE.md) (measurements of today's CPU path),
[UI-FRAMEWORK.md](../src/ui-framework/docs/UI-FRAMEWORK.md) ("Rendering is exchangeable", the
`Painter` interface, decision D29), [PLATFORMS.md](PLATFORMS.md).

## The problem

The DE10-Nano has two Cortex-A9 cores at 800 MHz and no GPU. The GUI renders every pixel in software
into a 1920 × 1080 × 32 bpp canvas and copies it to `/dev/fb0`, which the FPGA's scaler reads from DDR.

What [PERFORMANCE.md](PERFORMANCE.md) established:

- The path is **bandwidth-bound, not compute-bound**: writing a full 1080p frame costs about 12 ms,
  copying it to the framebuffer about 14 ms (≈ 600–700 MB/s). A full redraw of an empty screen is
  capped near 38 fps; with content it falls well below 30 fps.
- Dirty rectangles solved the idle and focus-change case: 7.8 ms (Systems) and 13.3 ms (Games) per
  frame while idle, against 38–40 ms with full redraw. The frame pace is fixed at ~30 fps
  (`kTargetFrameMs = 33` in `src/host/App.cpp`).
- Box art is **already pre-scaled on disk** (since 0.4.0: one BMP per view size, decoded by a worker
  thread). Scaling at draw time is avoided by design; what stays slow is the one-time scaling when a
  variant is created, and any feature that would need art at a size that is not prepared.

What the owner would like and the CPU path cannot deliver:

1. **60 fps** instead of 30.
2. **Effects that touch the whole screen every frame**, such as particles, animated backgrounds,
   zoom or cross-fades. Every one of them defeats dirty rectangles and lands on the 38 fps ceiling.
3. **Art at arbitrary sizes** without preparing a variant first.

## MiSTer constraints any solution has to respect

- **One FPGA core at a time.** While the GUI is visible, Main has the menu core loaded and the GUI
  draws into the Linux framebuffer that core shows. A GPU in the FPGA means a different core while the
  GUI is visible. Starting a game replaces it; returning to the GUI loads it again. Today the return
  also loads a core (the menu core), so the load itself is not new. What is new is everything that
  depends on the GPU core being present (see "Lifecycle").
- **DDR is shared.** The ARM, the scaler and any FPGA engine read and write the same DDR3. A GPU
  takes the drawing work off the CPU but not the memory traffic of a full-screen frame.
- **Input.** With the menu core loaded the GUI reads evdev directly. Under other cores Main grabs the
  input devices and passes them to the core, so a program running on such a core may have to get its
  input from the core rather than from evdev.
- **Pinned and tested.** The project ships only what it has tested (see CLAUDE.md, pinned Main
  binary). Any FPGA bitstream or driver the GUI depends on falls under the same rule.
- **1080p first.** The GUI is built for 1080p HDMI. A GPU option is only worth it if it holds the
  target at 1920 × 1080. The compact layout for a CRT is small and needs no GPU.

## Options

| | Option | Effort | Control | Solves 60 fps | Solves full-screen effects |
| --- | --- | --- | --- | --- | --- |
| A | Push the CPU path further | small to medium | full | for small changes only | no |
| B | Use an existing third-party GPU core | medium (renderer) plus external dependency | none | unknown, to be measured | probably, to be measured |
| C | Own 2D compositor in an FPGA core (GPL) | large | full | yes, by design | the effects it is built for |
| D | Lower the internal resolution | trivial | full | partly | partly, at visible quality cost |

D stays the last resort, as [PERFORMANCE.md](PERFORMANCE.md) already says. A, B and C follow.

### A. CPU path, further

Independent of any GPU decision, because the CPU renderer stays the default and the fallback:

- **60 fps when little changes.** With dirty rectangles a focus change costs a few milliseconds.
  The frame pace could follow the damage: 60 fps while the damaged area is small, 30 fps when a frame
  is (nearly) full. Needs measurement during navigation, which PERFORMANCE.md lists as not yet done.
- **Avoid the copy.** Check whether the framebuffer allows a virtual height of two frames and
  panning (`FBIOPAN_DISPLAY`): drawing into the hidden half and flipping would save the ~14 ms copy of
  full frames and remove tearing. Unknown whether Main's framebuffer setup and the scaler support it.
- **Bounded effects.** Particles and small animations inside a limited region (a focused tile, a
  banner) fit the dirty-rectangle model: pre-rendered small sprites, alpha-blended, damage limited to
  their bounding box.
- **Faster inner loops.** NEON for alpha blending and for the bilinear/area scaler in
  `src/device/Image.cpp` (34 ms measured even for a 1:1 copy before that case was short-cut), and
  glyph blending by rows (already listed in PERFORMANCE.md).

A does not deliver full-screen effects or 60 fps on full redraws. The bandwidth ceiling stays.

### B. Existing third-party GPU core

An existing third-party project implements a 3D GPU of roughly OpenGL ES 1.1 class in the MiSTer's
FPGA and runs source ports of PC games on the ARM against it. Its release package and its published
"sources" package were examined (2026-12-05 release). Findings:

**What it offers**

- A user-space library exposing a fixed-function OpenGL (ES 1.1 class, framebuffer objects, point
  sprites, two texture units), plus vendor functions to open, resize and close the context, swap with
  vertical sync, set the refresh rate and read per-frame statistics (CPU, driver and GPU time).
- 2D drawing through a patched SDL2 (its 2D renderer runs on the GPU).
- Display modes up to 1920 × 1080 on HDMI.
- A daemon that starts a registered program when the core is loaded; third-party programs are
  explicitly foreseen ("programs of your own" register through a drop-in file).
- Optional raising of the ARM clock to 1000 or 1200 MHz while a program runs.

**What is closed**

- The FPGA bitstream and the user-space driver are proprietary: copyright notice, no licence that
  grants rights, no source. The "sources" package contains only the open-source game ports, SDL2 and
  other libraries with their patches and build scripts; the driver's own sources are referenced by
  the build scripts but not included, and there is no HDL at all.
- An SDK for third-party programs is mentioned in the changelog but is not part of the packages and
  was not found publicly.

**Performance (the vendor's own figures, 3D games, not a GUI)**

- A Doom source port: ~166 fps at 640 × 480, ~90 fps at 1024 × 768, ~36 fps at 1920 × 1080.
- 1440 × 1080 is described as suitable "for lighter games"; another title keeps 100 fps at 960 × 720.
- At 1080p these 3D workloads are fill-rate bound. A 2D GUI (textured rectangles with alpha, text,
  little overdraw) is lighter, but **no figure for such a workload exists**. 60 fps at 1080p with a
  full redraw every frame is plausible but unproven.
- Textures whose sides are not powers of two are stretched by the driver; box art rarely has such
  sizes, so art would be uploaded padded or resampled.

**What it would mean for the GUI**

- **Lifecycle.** The driver ends its program when its core goes away. The GUI would be terminated
  at every game start and restarted on return: process start, library load and texture upload every
  time, and all in-memory state (caches, scroll positions, focus) must survive through files or be
  rebuilt. Whether a program can keep running across a core change is not documented.
- **Input.** Under that core, keyboard, mouse and up to six pads arrive through an event ring the
  core writes into DDR and the library reads. The GUI's evdev input layer (controller mapping,
  arcade encoders, kiosk PIN pad) would need a second source.
- **Low-level access.** The driver maps `/dev/mem` and writes the framebuffer and the core's control
  block directly. It owns the display while it runs.
- **Stability.** A beta with frequent driver and core releases (more than twenty driver versions
  within a few weeks in late 2026). The project cannot pin, test-gate or fix it, which conflicts with
  the "ship what was tested" rule.
- **Licence.** The GUI is GPL-3.0. Loading a closed library into a GPL program is not covered by
  the GPL's system-library exception in any obvious way. The GUI could never ship the library; users
  would install the third party's package themselves. The copyright holders of the GUI could add a
  linking exception for their own code, but every GPL-only library linked into the GUI would have to
  be checked too. This needs a clear answer before any code is written (not legal advice).
- **Installation.** Installing the third party's package writes outside `/media/fat/mister-pat`
  (its own folders, a line in `linux/user-startup.sh`), which the project does not do on its own.

**Assessment.** Technically attractive and architecturally prepared for (the `Painter` interface).
Blocked by three open questions that only the third party can answer (SDK access and terms, licence
for a GPL frontend, surviving a core change) and by one measurement that has not been made (a GUI
workload at 1080p). Acceptable only as an **optional** renderer, with the CPU renderer as default
and fallback, never as a requirement.

### C. Own 2D compositor in an FPGA core

A GUI does not need a 3D GPU. What it needs maps to a small, fixed-function **2D compositor**:

- a static background layer (the prepared page background);
- a number of scaled, alpha-blended image layers (box art, icons) read directly from DDR;
- a sprite layer for particles (many small copies of a few textures);
- the CPU-drawn layer (text, chrome) composited on top with per-pixel alpha.

Output is generated on the fly per scanline, so there is no full-frame write at all: the bandwidth
problem disappears for the layers the hardware composites. Scaling, fades and zoom become register
writes.

Characteristics:

- **Full control and GPL**, pinned and tested like everything else.
- **Large effort**: HDL design, timing closure, a Linux driver (register block and DDR buffers via
  `/dev/mem` or a small kernel interface), and a `Painter` implementation.
- **Where it lives**: inside a menu-core variant that keeps everything the menu core does today. Main
  loads `/media/fat/menu.rbf`; replacing it is a system-level change that updates by other tools may
  overwrite. Shipping it as a separate core the GUI loads has the same lifecycle questions as B.
- Input stays on evdev if it stays the menu core.

Assessment: the only option that solves both 60 fps and full-screen effects under the project's own
control. A project of its own, worth doing only if the GUI's direction needs those effects.

## Outline specification: a GPU renderer

Valid for B or C; the hardware below the renderer is exchangeable. This sharpens the sketch in
[UI-FRAMEWORK.md](../src/ui-framework/docs/UI-FRAMEWORK.md).

### Scope

- A second implementation of `ui::Painter` in `src/ui-framework/render/gpu/`, plus a presenter for
  the device's GPU context. Components and screens are not touched.
- The CPU renderer remains the default. The GPU renderer is chosen at start when the hardware is
  present and passes a self-test; otherwise the GUI starts on the CPU renderer without user action.
- `src/app/` and `src/ui-framework/` stay free of `device/` and `host/`. Hardware access (library
  loading, core detection, input ring) lives in `src/host/`.

### Frame model

- `caps().damageTracking = false`: every frame that has any change is drawn completely and presented
  on vertical sync. Frames without change are not drawn.
- Target: 60 fps at 1920 × 1080 on the busiest screen (Games grid with box art), measured with the
  renderer's statistics.
- `beginFrame` ignores the dirty list; `drawBackdrop` draws the page background as one textured quad.

### Primitives

| Painter call | GPU mapping |
| --- | --- |
| `fillRect`, `fillRoundedRect`, `strokeRoundedRect` | quads; rounded corners from a small corner texture or an alpha mask |
| `fillGradient` | quad with vertex colours |
| `drawImage(image, dst, alpha, radius)` | textured quad, modulated alpha, corner mask for `radius` |
| `drawText` | glyph atlas texture per font role and size, one quad per glyph, batched |
| `drawIcon` | icon atlas (rendered once by the CPU from the vector definitions) |
| `pushClip` / `popClip` | scissor rectangle |

Batching: one vertex buffer per frame, sorted by texture where order allows, so that a screen costs
a few dozen draw calls.

### Textures

- Images keep their stable id (as specified): one texture per id, uploaded on first use, released
  with the image. The `ImageCache` limits (entries, MiB) bound texture memory too.
- Uploads happen at frame start for images the artwork worker completed, with a per-frame budget so
  that a full page of new art does not stall a frame.
- Non-power-of-two images are padded into the next power-of-two texture with adjusted texture
  coordinates if the hardware requires it.

### Lifecycle

- At start: detect the hardware, open the context, upload the atlases, then show the first frame.
- If the hardware can disappear (another core loaded), the GUI must expect to be terminated and
  restarted. Required: state that matters (tab, focus, scroll position, pending operations) is
  persisted often enough that a restart returns to the same place, and start-up to first frame stays
  under the time of today's return to the GUI.
- If the hardware reports a fault, the GUI restarts on the CPU renderer and logs why.

### Input

- An input source alongside evdev that reads events from the core when the GPU core passes input
  on, mapped to the same internal events as evdev, so that controller mappings, kiosk mode and
  attract mode work unchanged.

### Design rules

Decision D29 stays: the look does not depend on the renderer. Zoom, shadows, cross-fades or
particles that only the GPU renderer can afford need an explicit owner decision, and a CPU-renderer
equivalent or a defined absence on the CPU path.

### Testing

- Golden images stay CPU-only; the GPU renderer is compared by tolerance and by eye.
- A benchmark mode that renders a fixed scripted sequence on each renderer and reports mean and worst
  frame time.

## Go / no-go criteria

Before any implementation of B:

1. Written answers from the third party: SDK access, permission and terms for a GPL-3.0 frontend
   to load the library, whether a program can survive a core change, and how stable the API will be.
2. A throwaway measurement on a device (with the owner's consent, since installing the package writes
   outside `/media/fat/mister-pat`): 1920 × 1080, a screen's worth of box-art quads with alpha, text
   and a few hundred particles, full redraw every frame. Go only if it holds 60 fps with margin.
3. Restart time of the GUI to first frame, measured, below today's return-to-GUI time.

Before any work on C: an owner decision that full-screen effects are part of the GUI's direction,
then a feasibility study (FPGA resources left in the menu core, DDR bandwidth available beside the
scaler, how a menu-core variant is shipped and kept).

## Open questions for the owner

- Which goal matters most: 60 fps, full-screen effects, or arbitrary art sizes? A alone covers part
  of the first; B and C are only justified by the second.
- Is an optional, externally installed renderer acceptable at all, given the pinning rule?
- Should the third party be contacted (go / no-go criterion 1)?

## Recommendation

1. Do the parts of **A** that are independent of everything else first (damage-dependent frame pace,
   the page-flip check, NEON loops). They help on every path.
2. Treat **B** as an option that is parked until criterion 1 is answered. Do not build against it
   before.
3. Keep **C** as the long-term path if full-screen effects become a product goal.

## Proof of concept for option C (owner decision 2026-12-06)

The proof of concept concentrates on option C, in its smallest form: a **2D blitter** in a variant of
the menu core. The CPU issues drawing commands through a ring buffer in DDR; the FPGA executes them
(fill, copy, blend an image with alpha, optionally scaled, draw many small sprites) into the
framebuffer that the scaler already shows. The video path stays as it is.

One test scene, two renderers, one comparison. The scene is the **Fancy Screensaver**. It is
deliberately the worst case for the CPU path (the whole screen changes every frame, so dirty
rectangles save nothing) and uses exactly the operations the blitter is built for. Whether the plan
works is then read off a table.

### Goal 0: the Fancy Screensaver and a benchmark, on the CPU renderer

Built first. It is useful even if nothing follows, because it measures where the CPU path really ends.

**The scene** (an animation model, no drawing code):

- **Background:** a dark page background with a slow gradient, redrawn completely every frame on
  purpose.
- **Particles:** N points of light from a few small pre-rendered sprites (for example 16 × 16 and
  32 × 32 with soft alpha). Each has position, velocity, size, alpha and lifetime; they drift, fade in
  and out and respawn. Normal alpha blending only (additive blending only if the blitter gets it too).
- **Box art:** M covers from the real library (the prepared box-art variants, loaded by the existing
  image worker). Each cover runs its own cycle: fade in, move along a path while growing from about
  60% to 110% of its size, fade out, next cover. Covers overlap, so alpha blending and scaling happen
  every frame at changing sizes. This is what the CPU path is worst at, and what the owner could not
  do before (art at arbitrary sizes).
- **Statistics overlay:** drawn by the CPU as the last step, so it is identical on every renderer.

**Rules that make the comparison fair**

- The scene advances by a **fixed time step** (1/60 s) per frame from a fixed seed, so every renderer
  executes the same sequence of states and only the time per frame differs. The real clock only
  paces.
- The scene talks only to `ui::Painter` (which already offers `drawImage` with a destination
  rectangle and alpha). No renderer-specific code in it.
- A load scenario with steps shows where a renderer gives out: for example particles
  0 → 100 → 300 → 1000 and covers 2 → 4 → 8 → 12, each held for 5 seconds (30 to 60 seconds in
  total).
- Always 1920 × 1080, full redraw, vertical sync off for the measurement, so the true frame time
  shows and is not rounded up to 60 or 30 fps by a synced display.

**Where it lives.** The scene model and the benchmark runner go into the framework
(`src/ui-framework/bench/`, a build target of its own beside the demo), because the framework knows nothing of the app; covers come in as plain
image files. On the device the same code is started by a hidden development switch in the host
(`poc/saverbench`) with the library's real box art later. The product's screensaver settings do not change;
"Fancy" may become a style later if it earns it.

**Status (2026-12-06): Z0 is implemented for the host.** `src/ui-framework/bench/`: `FancyScene`
(the animation model and its draw function, procedural covers, sprites and glow), `Bench` (frame-time
statistics, phase split, process CPU share, scene hash, CSV) and `main.cpp` (the host runner).

```
make -C src/ui-framework                      # builds build/ui-demo and build/ui-bench
make -C src/ui-framework bench                # runs the scenario into build/bench-out/bench.csv
build/ui-bench --seconds-scale 0.2 --png      # a short run with a screenshot of each step
```

Findings so far: the scene is **identical from run to run** (the `hash` column, taken on the last frame
of each step before the overlay, is the same in repeated runs, and the same on the Mac and on the device). Measuring is unsynchronized, so the
numbers are the true frame time. The Mac's figures say nothing about the device. Still to do for Z0:
the first run on the device (announced beforehand, with a time limit, as for every long job on the
MiSTer), see "Running it on the device". Also open: `Painter` has no additive blend yet, so particles
use normal alpha.

### Running it on the device

Decision (2026-12-06): the device runner is a **standalone tool in `poc/`**, not a switch inside the
GUI. The GUI stays untouched and no release carries it. (The earlier idea of a hidden `--saver-bench`
switch in the host is dropped; the framework's bench library is the same either way.)

- `poc/saverbench.cpp`: the Fancy Screensaver through the CPU renderer, optionally presented to
  `/dev/fb0` with the host's own `Framebuffer`, so the real present cost is in every frame's time.
  A hard time limit (`--max-seconds`, default 120), Ctrl-C and SIGTERM end the run cleanly. With
  `--present fb` it saves the framebuffer first and restores it at the end, so the GUI's picture
  comes back.
- `poc/saverbench-run.sh`: pauses the GUI's process (SIGSTOP, never kill) for the run and continues
  it when the script ends, however it ends. Without it the GUI keeps counting idle time and could
  start its screensaver or Attract mode, which loads a game's core, in the middle of a measurement.
- Build: `make build/poc/saverbench` (one static ARM binary; nothing else is installed).

Steps, each announced before it runs and each bounded:

1. **Copy** the two files into `/media/fat/mister-pat/bench/` (inside the project's own folder):
   `scp build/poc/saverbench poc/saverbench-run.sh root@<ip>:/media/fat/mister-pat/bench/`.
2. **No display, short:** `saverbench-run.sh --present none --seconds-scale 0.2 --max-seconds 60`.
   Draws nothing on the television. Shows what the CPU renderer costs on the device. About a minute
   at most (done 2026-12-06, see "First measurement on the device"; use `--max-seconds 120` so that
   the repeat step is reached too).
3. **With display, short:** the same with `--present fb`. The scene appears on the television for
   the run and the GUI's picture returns afterwards. Adds the cost of the copy to the framebuffer.
4. **Full run:** `--seconds-scale 1 --max-seconds 300` once 2 and 3 behave. At 5 to 10 fps the heavy
   steps take minutes, which is the point.
5. **Fetch the CSV** from `/tmp/saverbench.csv` (RAM, not the SD card) with `scp` and record the
   numbers in `PERFORMANCE.md`.

Before a run, check that the device is quiet (`top`: no scan, download or update running) and note
the ARM clock; a busy background changes the numbers. Remove `/media/fat/mister-pat/bench/` when
done, or keep it for repeat runs: it is only the two files.

### First measurement on the device (2026-12-06, CPU renderer, no present)

Setup: DE10-Nano, Linux 6.18.38, idle before the run (load average 0.04), the GUI paused by
`saverbench-run.sh`, `--present none --seconds-scale 0.2` (60 frames per step), 1920 × 1080, the
framework's CPU renderer exactly as the GUI uses it today (`Canvas::drawImage`). The run hit its 60 s
limit after step 5, so the repeat step 6 did not run; the next run gets `--max-seconds 120`. Files:
`build/bench-device/run1-none.csv` and `run1-none-monitor.csv`.

| Step | mean ms | p95 ms | fps | frames over 16.7 ms |
| --- | --- | --- | --- | --- |
| background only | 10.8 | 11.6 | 92 | 3% |
| 2 covers, 1 glow | 112.3 | 117.7 | 8.9 | 100% |
| 4 covers, 100 particles, 1 glow | 143.0 | 148.4 | 7.0 | 100% |
| 8 covers, 300 particles, 2 glows | 260.0 | 271.7 | 3.8 | 100% |
| 12 covers, 1000 particles, 3 glows | 467.0 | 487.7 | 2.1 | 100% |

What it shows:

1. **The scene is bit-identical on the Mac and on the device.** The scene hashes of all five steps
   (the canvas before the overlay) are the same on the x86/arm64 Mac build and on the ARM binary. That
   makes the CPU renderer a trustworthy reference for comparing any other renderer pixel for pixel,
   and corrects the earlier assumption that hashes could differ between machines.
2. **Even the empty background costs 10.8 ms** (8.5 ms of it the full-screen gradient), before the
   copy to the framebuffer, which earlier measurements put at about 14 ms. A full redraw with nothing
   on it is therefore already near 25 ms with the present: the bandwidth wall from PERFORMANCE.md.
3. **Drawing scaled, translucent images is very slow with the current painter**: 2 covers and one
   large glow cost 100 ms, about 5 Mpixel/s. `Canvas::drawImage` scales by a division per pixel and
   blends in plain integer code. This baseline is "the painter as it is", not "the best the CPU can
   do". An optimized CPU path (fixed-point stepping, NEON, no divisions) would be several times
   faster and should be measured as its own row, so that the blitter is compared with the best CPU,
   not the slowest. The bandwidth floor above stays: an empty frame cannot get below about 25 ms.
4. **One core is saturated, the other idle**: cpu0 100%, cpu1 about 4% during every step. The
   renderer is single-threaded.
5. **Temperature could not be observed**: on this kernel `/sys/class/thermal` does not exist,
   `/sys/class/hwmon` is empty and there is no cpufreq. Linux sees no temperature and no CPU clock.
   The monitor records load, memory and the (absent) sensors; the repeat of the light step at the end
   of the scenario is the indirect check (a slower frame than step 2 after the heavy steps means the
   device slowed down). For a real reading: an external thermometer or thermal camera on the heat sink.
   **Consequence for the FPGA work:** our own menu-core variant should include the FPGA's
   temperature sensor and publish it in the control block, so that load tests on the engine can be
   watched.

### Measurement

Per run and per load step, written to a CSV (on the device to `/tmp`, in RAM, then fetched):

| Metric | Meaning |
| --- | --- |
| frame time: mean, p50, p95, p99, worst | the deciding number; the mean alone hides stutter |
| fps | at the measured mean, unsynced |
| missed 60 Hz deadlines | share of frames longer than 16.7 ms |
| phase split | scene update, render (pixels or commands), wait (fence or copy), overlay |
| ARM busy share | per core from `/proc/stat`: what the renderer leaves free for the rest of the GUI |
| blitter busy and bytes | from the control block (Goal 1 only) |
| picture check | by eye plus a screenshot per step; scaler starvation shows as flicker or torn lines |

The overlay shows the current fps, the frame time (mean and worst of the last second) and the load
step, so the numbers can be read live as well as from the file.

### Goal 1: the 2D blitter, same scene

The same scene, unchanged, drawn through a new renderer that turns primitives into blitter commands.
The scene needs only this much, and that is all the first version builds:

| Needed by the scene | Blitter command |
| --- | --- |
| background | `FILL` / `COPY` |
| covers, scaled, with alpha | `BLEND` with scaling (nearest first, bilinear when it fits) |
| particles | `SPRITES` (or `BLEND` per particle) |
| frame end, source reuse | `FENCE` |
| presenting | `FLIP` (stage P4); single buffer before that |
| statistics text | none: stays on the CPU, small area, written after the fence |

Text, rounded corners, strokes and gradients on the FPGA are not part of the proof of concept.

Interface sketch: a control block (one page in DDR: magic and version written by the core as the
GUI's handshake, ring head from the ARM, ring tail from the FPGA, frame counter at vertical blank,
error flags, performance counters), a command ring of fixed-size commands, and an image pool the
FPGA reads as sources. The ARM writes there through `/dev/mem`, uncached. If the handshake fails,
the GUI uses the CPU renderer. The core is loaded from `/media/fat/mister-pat/menu.rbf` by a
small addition to the Main patch, falling back to the stock `menu.rbf`; the stock file is never
touched, and deleting ours restores the old behaviour.

To keep the blitter honest, a C++ reference model executes the same commands on the CPU. The
simulation of the HDL is compared against it, and it is compared against the CPU renderer. It also
lets the whole new renderer run and be tested on the Mac without hardware.

### Stages

Each stage ends with a measurement and a go / no-go decision.

| Stage | Content | Go when |
| --- | --- | --- |
| Z0 | Goal 0 complete: scene, fixed step, load steps, overlay, CSV; runs on the Mac and on the device; results recorded in PERFORMANCE.md | numbers exist and reproduce within a few percent between runs |
| P0 | Toolchain: build the stock menu core from source unchanged, load it from `/media/fat/mister-pat/menu.rbf`, fall back to stock when absent | GUI behaves exactly as with the stock core |
| P1 | Control block, ring, `FILL` and `COPY`, performance counters; a throwaway test program fills and copies; compare with the ARM's ≈ 600 MB/s | clearly faster than the CPU, no picture errors |
| P2 | `BLEND` at 1:1 with alpha; reference model; simulation equals the model bit for bit; the scene on the model on the Mac | model equals the CPU renderer within tolerance |
| P3 | Scaling in `BLEND`, `SPRITES`, `FENCE`; the scene on the device through the ring | scene runs, picture correct |
| P4 | Double buffering, 60 Hz pacing, full load scenario on both renderers | success criteria below |

A negative result at P1 is cheap, which is why P1 comes before any work on `BLEND`.

### What counts as success

Judged on the heaviest load step, on the same device:

| | CPU renderer (to be measured in Z0) | Blitter, success |
| --- | --- | --- |
| Mean frame time | at least ≈ 26 ms before any content (the measured copy cost alone) | ≤ 16.7 ms with margin |
| p99 frame time | expected above 33 ms in the heavy steps | ≤ 16.7 ms: 60 fps held |
| ARM busy share | one core near 100% | clearly lower: the CPU only issues commands |
| Picture | correct | correct: no scaler starvation, no tearing with double buffering |

The proof of concept is **negative** if the blitter does not hold 60 fps in the heavy steps, if it
holds it only while the scaler shows errors (DDR bandwidth is shared between the ARM, the scaler
and the blitter), or if issuing commands costs the CPU about as much as drawing. Then the findings
go into this document, and the next decision is a scanline compositor (layers combined while the
picture goes out, no frame written at all) or dropping the idea.

### Not part of the proof of concept

- No change to the product's screens: Systems, Games and the rest keep the CPU renderer.
- No release: the menu-core variant is not shipped, and the Main patch change is development-only
  until the proof of concept is judged.
- No new setting.

### Open before starting

- FPGA toolchain: Quartus runs on x86-64 Linux or Windows only, so the Apple Silicon machine needs
  an x86-64 Linux machine or VM for P0 onward. Z0 needs none of this and can start at once.
- Licences of the menu core and MiSTer's shared `sys/` framework against the GPL-3.0 release.
- The memory window for ring and pool in DDR must be checked against what Main and the kernel
  already place there (Main uses `0x20000000` upward for the core's framebuffer and three Linux
  framebuffers, `video.cpp`).
- Flipping buffers: through a small Main command or inside the core. Decided during P4.

## Final goal: a depth GUI on a real 3D accelerator (owner, 2026-12-06)

The blitter is a stepping stone. The destination is a **3D accelerator in the FPGA** (a 3dfx-class,
fixed-function triangle engine) and a GUI that uses depth, light and perspective. This section
specifies that destination so that the proof of concept is built on blocks the destination reuses.
Nothing here is decided beyond the direction; sizes and budgets are estimates until measured.

### The look

- **Box art as 3D objects.** Each cover is a thin slab (a box with a few millimetres of thickness
  and slightly bevelled edges) with the box art as its front texture and a plain or darkened
  material on back and edges.
- **Tilt.** In a camera with perspective, covers are slightly rotated about the vertical and
  horizontal axes (a few degrees up to roughly fifteen), so the grid reads as a surface in space.
  The focused cover turns a little towards the viewer and lifts; the others sway very slowly or hold
  still. A tilt, not a spin: calm, as the design premise asks.
- **Back light.** A few light sources behind the covers, out of view. They light the covers' edges
  and bevels (a rim of light, the "plastic" look) and bloom softly around the silhouettes. The front
  of a cover keeps a minimum brightness so the art stays readable (accessibility: readability beats
  atmosphere).
- **Particles that take part in the light.** Dust and sparks in the space between and behind the
  covers. Their brightness follows the same lights (closer to a light is brighter), their size and
  alpha follow depth, and covers occlude them. That is what gives depth.
- **Atmosphere.** A little depth fog towards the back, light halos as additive sprites, an
  animated background that is lit by the same lights.

Design rules that change (owner decision, replacing D29 for this look): zoom, perspective, light,
tilt and parallax become part of the GUI's look instead of being forbidden effects. What stays:

- **Readable first.** Text, tile borders and focus stay crisp, are drawn on top and never tilt. The
  focus indicator stays a clear border (the design and accessibility premises).
- **Calm.** Slow, small motion; nothing that moves while the user reads.
- **Switch-off.** A reduced-motion setting and the High-contrast theme switch tilt, sway and
  particles off; the CPU renderer shows the flat look (today's GUI) on a machine without the
  accelerator. The flat look is the fallback and the reference, not a deprecated mode.

### What a 3dfx-class engine gives and lacks

Of the original 1996 chip, from general knowledge (to verify against the chosen core): fixed
function, no transform and lighting in hardware (the CPU transforms and lights vertices), one
triangle setup unit, Gouraud-shaded and textured triangles with bilinear filtering, texture sizes up
to 256 × 256, a few MB of texture memory, 16-bit colour and 16-bit Z, alpha blending, fog, dithering,
about one pixel per clock. Consequences for this GUI:

| Need | How a fixed-function engine does it |
| --- | --- |
| Perspective camera, tilt | transform vertices on the ARM (NEON); a cover is a few dozen vertices, a screen of 30 covers a few thousand |
| Lighting | **per vertex on the ARM**: each vertex colour is ambient plus a sum over the lights (diffuse and a rim term); covers are tessellated finely enough (for example 8 × 8 per face) that Gouraud interpolation looks smooth. No per-pixel lighting needed |
| Box art on a surface | textured triangles; a prepared cover (245 × 245) fits in a 256 × 256 texture as it is |
| Glows, halos, light shafts | additive-blended textured quads (soft sprites) |
| Particles lit by lights | one textured quad per particle with a vertex colour computed on the ARM from the lights; sorted back to front or Z-tested against the covers |
| Depth cues | Z buffer, fog, perspective size |
| Overlay UI | not in 3D: a separate layer (below) |

Where the original chip is too small and a new engine must exceed it:

- **Resolution and fill rate.** About one pixel per clock cannot fill 1080p at 60 fps with overdraw:
  1920 × 1080 × 60 ≈ 124 Mpixel/s *before* overdraw, and a lit scene with particles overdraws two to
  three times. At 960 × 540 the same scene needs about 31 Mpixel/s before overdraw. **The 3D scene is
  therefore rendered at a lower resolution** (960 × 540 or 1280 × 720) and enlarged.
- **Colour depth.** 16-bit colour bands visibly in dark gradients and soft glows, which is what this
  look is made of. The new engine should render and blend in at least 8 bits per channel, or dither
  well (ordered dither plus a reconstruction filter, as the original did).
- **Texture memory.** A few MB holds about 30 covers at 256 × 256 × 16 bit; the new engine should
  read textures from DDR through a cache, with a pool managed by the host (as the image cache is
  today).
- **Sorting.** Alpha-blended particles and halos need back-to-front order or an additive blend (order
  independent). Additive for light, plain alpha only where order is controlled.

### The layer model

The crisp 1080p text and borders must not be rendered at 960 × 540. The picture is therefore
composed of layers:

```
  3D scene   low resolution, rendered by the engine (covers, lights, particles, halos, background)
      +
  UI layer   1920 × 1080, ARGB, drawn by the CPU renderer, persistent, damage-tracked
             (text, borders, focus, chrome, dialogs)
      =
  picture    scaler input
```

How the layers are put together is open and is the main architectural question:

- **Resolve pass:** the engine upscales the scene and blends the UI layer over it into the 1080p
  framebuffer in DDR, which the existing scaler shows. Simplest, close to today's path. Per frame
  it reads the UI layer, writes the frame and the scaler reads it: roughly 25 MB, 1.5 GB/s at 60 fps,
  heavy on DDR3 shared with the ARM.
- **Scan-out composition:** the layers are combined while the picture goes out (the scanline
  compositor, "C2" above), so no frame is written. Least bandwidth, but it touches the video path
  of MiSTer's shared framework and is the riskiest part.

The proof-of-concept blitter (`COPY`, `BLEND`, `SPRITES`) is already the resolve pass in its simplest
form. The choice between the two is made with measurements from the proof of concept.

### Budgets (estimates, to measure)

| | Target |
| --- | --- |
| Frame rate | 60 fps, p99 frame ≤ 16.7 ms |
| Scene resolution | 960 × 540 first; 1280 × 720 if it holds |
| Covers on screen | up to about 30 slabs, each about 100 to 300 triangles (tessellated for vertex lighting) |
| Particles | a few hundred, up to 1000 |
| Lights | 2 to 4 |
| ARM work per frame | transform and light a few thousand vertices (NEON): well under 2 ms |
| Overdraw | at most about 3 on average |
| Peak fill | about 100 Mpixel/s at 960 × 540 and 3× overdraw: 1 pixel per clock at 100 MHz or more |

### 1080p at 30 fps: how (owner question, 2026-12-06)

All numbers here are **estimates** from arithmetic and from the chip's data sheet figures, to be
checked by the reference model (Goal 2) and by measurement.

**The naive cost.** 1920 × 1080 = 2.07 Mpixel; at 30 fps that is **62 Mpixel/s per layer of
coverage**. A lit scene with covers, halos and particles covers a pixel two to three times, so about
125 to 190 Mpixel/s. A one-pixel-per-clock engine at 100 MHz delivers at most 100 Mpixel/s, and the
open Voodoo design measured about 40 Mpixel/s on the same chip. Memory is the second wall: a
textured, blended, Z-tested pixel that goes through DDR costs roughly 14 bytes (texture read, colour
read and write, Z read and write); 190 Mpixel/s would need ≈ 2.6 GB/s, more than the DDR3 can give
while the scaler and the ARM share it. **The straightforward design cannot do 1080p, not even at
30 fps.** The way to 1080p is to remove work, not to make the same work faster:

1. **Render in tiles, in on-chip memory.** The frame is cut into tiles (for example 64 × 64). The
   ARM sorts the frame's triangles into tiles (a list per tile; a few thousand triangles are cheap
   for the CPU), and the engine renders one tile at a time in the chip's block RAM: colour and any Z
   stay on chip, blending happens on chip, and each pixel is written to DDR **once**. A 64 × 64 tile
   with 32-bit colour needs 16 KB; the Cyclone V has about 690 KB of block RAM in total. The DDR
   traffic per frame drops to the texture reads (cached) plus 8.3 MB of final colour: about
   250 MB/s at 30 fps, instead of gigabytes.
2. **Skip what did not change.** Tiles without any moving thing (a static corner of the background)
   are not rendered and not written. The CPU knows which tiles its lists touch. At 30 fps with
   gentle motion this is a large part of the screen on many frames; with particles all over the
   screen it is less, so it is a bonus, not the plan.
3. **Do not draw large soft things as large quads.** Halos, light cones and the lit background are
   the biggest fill consumers when drawn as big alpha quads. They are low in detail, so:
   - the **background and the light falloff are computed per pixel by the engine** from a few
     parameters (radial gradients around the light positions, a vertical gradient), as the tile's
     starting colour, without a texture read and without a triangle;
   - **glows are rendered at quarter resolution** (480 × 270) and added on top while the tile is
     written.
4. **No Z buffer in the first engine.** Covers in a grid do not interpenetrate, and particles and
   halos are billboards. The ARM sorts objects back to front (painter's algorithm) and the engine
   blends in order. That removes the Z reads and writes completely (even on chip, it saves block
   RAM and logic), and makes the engine a *textured, Gouraud-shaded triangle* engine with blend
   modes: smaller than a Voodoo. A Z buffer can come later if an effect needs it.
5. **More than one pixel per clock.** Two pixel pipelines at 100 MHz give 200 Mpixel/s peak,
   limited mainly by texture cache ports (bilinear needs four texels per pixel; banked block RAM
   gives them in one clock). Twice the logic of one pipeline; timing closure at 100 MHz on a
   Cyclone V is realistic, 150 MHz for a complicated pipeline is not to be assumed.

**Budget for a typical Games screen at 1080p, 30 fps (estimate)**

| Layer | Pixels per frame | Cost per pixel | Notes |
| --- | --- | --- | --- |
| Background and light falloff | 2.07 M | computed on chip, no memory | the tile's starting colour; roughly free next to texturing |
| Covers (about 16 slabs, ≈ 260 × 260 each, opaque) | ≈ 1.1 M | textured, bilinear, Gouraud | the main cost; edges and bevels add little |
| Particles (500 at about 24 × 24, alpha) | ≈ 0.3 M | textured, additive or alpha | |
| Glows at quarter resolution | ≈ 0.13 M | textured, additive | upscaled while written |
| UI layer (text, borders), composited | ≈ 0.5 M (non-empty part) | one texture read, alpha | only where the UI layer has content |
| **Textured pixels in total** | **≈ 2.0 M per frame ≈ 60 Mpixel/s at 30 fps** | | |

About 60 Mpixel/s of textured work plus the on-chip background: one pixel pipeline at 100 MHz is
borderline, **two pipelines give a factor of about three of margin**. At 60 fps the same scene needs
about 120 Mpixel/s: possible only with the second pipeline and little else going on. That matches
the owner's priority: 1080p at 30 fps first, 60 fps if the numbers allow.

**What stays uncertain**

- Whether the Cyclone V leaves room for two pipelines, a tile buffer, a texture cache with four read
  ports and MiSTer's framework around them. Only a synthesis tells.
- The tile lists: how the ARM hands them over (a list per tile in DDR, read by the engine) and what
  the ARM spends on binning per frame (to be modelled; a few thousand triangles in NEON should stay
  well under 2 ms).
- Texture traffic: sixteen 245 × 245 covers at 32 bit are 3.8 MB; the cache hit rate with
  perspective-tilted covers needs to be measured in the model.
- A softer fallback exists if 1080p does not close: render the covers at 1280 × 720 and let the
  scaler enlarge (1.5×). It reduces the pixels by 55%, but box art loses sharpness, the content the
  GUI is about. Last resort.

**Consequence for the plan.** The first engine is a **tile-based, textured, Gouraud-shaded triangle
engine with blend modes and an analytic background**, no Z buffer. Goal 2 models exactly this
(tiling, painter's order, analytic background, quarter-resolution glow) and counts pixels and
texture reads per frame, so that the table above becomes measured numbers before any HDL is written.
The blitter proof of concept keeps its role: its DDR masters, texture reads and write path are the
parts the tile engine reuses; its command ring grows into the tile lists.

### Which 3D core

| Route | Notes |
| --- | --- |
| **Own engine, grown from the blitter** | The proof-of-concept blocks (DDR read and write master, texture sampler with bilinear filter, alpha blend, command ring, control block) are exactly what a triangle engine needs. Adding an edge-function rasterizer, perspective-correct texturing, Gouraud interpolation and a Z buffer turns "scaled textured rectangle" (two triangles) into the general case. Full control, GPL, designed for this look (8-bit channels, no 640 × 480 limit). Largest effort. |
| **An open-source Voodoo reimplementation** | Reimplementations of the original chip exist as open projects (one in SpinalHDL, which generates Verilog; others are closed or unclear). None is confirmed on MiSTer. They target the original's register interface and limits (resolution, 16 bit) and would be tied to the PC-card model (a driver speaking Voodoo registers). Licence, size on a Cyclone V, and DDR behaviour all have to be checked. Possible as a source of ideas or a base; not assumed. |
| **A closed third-party core** | Parked, see option B. |

**Direction:** grow our own engine from the blitter, designing the blitter's blocks now so the
triangle engine reuses them (a textured, blended rectangle is two triangles with a screen-aligned
edge setup). Study open Voodoo reimplementations for verification ideas, resource figures and
register-level behaviour of a known-good design; treat reuse as a possible shortcut, not a plan.
**Decision (owner, 2026-12-06): our own engine, grown from the blitter. OpenGL is out, as an API
and as a layer. A 3dfx Voodoo is not a requirement; it is an inspiration** (a small fixed-function
pipeline, a register-level model, a retro look, a way to verify). Open Voodoo reimplementations are
studied for ideas and may be borrowed from where it saves time, but nothing is built to fit them.

### Evaluation: SpinalVoodoo (open-source 3dfx Voodoo Graphics in SpinalHDL)

Read from the public repository (`fayalalebrun/SpinalVoodoo`) on 2026-12-06: README, directory
layout, `Config.scala`, licence, commit log. Nothing was built or run.

**What it is**

- A SpinalHDL (Scala) implementation of the original Voodoo Graphics chip (SST-1). SpinalHDL
  generates Verilog; the board flow then uses Quartus.
- Complete pixel pipeline: triangle setup and edge-function rasterization, Gouraud colour, Z and
  W buffer, perspective-correct textured spans, bilinear filtering, fog, alpha test and blend
  (ten source and ten destination factors), chroma key, 4×4 and 2×2 ordered dither, fast fill,
  buffer swap with vsync, linear frame buffer access, mip level selection.
- **Verified against the real thing:** a software reference model, trace capture and replay of Glide
  programs (Tomb Raider, Quake and others) with pixel comparison between model and simulation, plus
  a Verilator simulation. This is the verification infrastructure that option C needs anyway.
- Missing per its own list: trilinear blending, multi-texture chaining, stipple, chroma range, a
  memory FIFO, PCI configuration space.
- **It targets the DE10-Nano.** The repository has a Quartus project, a Qsys system, a Linux
  driver (Glide on top of memory-mapped registers) and a README column with measured DE10-Nano
  throughput against an original Voodoo 1.
- **Licence:** CERN-OHL-W 2.0 (weakly reciprocal). The repository also holds third-party code under
  other licences (Glide sources, an emulator); only `src/voodoo` and `hw/` would matter to us.
- **Maturity:** one main author (208 commits), last push October 2026, 316 stars. No MiSTer port
  known.

**Measured throughput on the DE10-Nano (the README's figures; the clock and the build are not
stated, to find out)**

| Workload | Small triangles (25 px) | Large triangles (1000 px) |
| --- | --- | --- |
| Flat shaded | ≈ 605 Ktri/s | ≈ 64 Ktri/s ≈ 64 Mpixel/s |
| Gouraud + fog + alpha + Z | ≈ 299 Ktri/s | ≈ 42 Ktri/s ≈ 42 Mpixel/s |
| Textured + fog | ≈ 274 Ktri/s | ≈ 51 Ktri/s ≈ 51 Mpixel/s |
| Textured + fog + alpha + Z | ≈ 274 Ktri/s | ≈ 41 Ktri/s ≈ 41 Mpixel/s |

**What this means for the look (estimates)**

- Fill rate for textured, blended, Z-tested pixels is about **40 Mpixel/s**. At 60 fps that is
  ≈ 0.68 Mpixel per frame of drawn pixels, overdraw included.
  - 960 × 540 (0.52 Mpixel) at 60 fps leaves only ≈ 1.3× overdraw: too little for lights, halos
    and particles. At **30 fps** it leaves ≈ 2.6×.
  - **640 × 360** (0.23 Mpixel) at 60 fps leaves ≈ 2.9×, close to the 3× budget above.
- Triangle rate for small triangles is ≈ 270 K/s, so ≈ 4,500 per frame at 60 fps. Thirty slabs at a
  few hundred triangles each (the budget above) is too much; the tessellation for vertex lighting
  must be coarser (for example 4 × 4 quads per face), or fewer covers get full detail.
- The chip is a **16-bit RGB565** machine with a 16-bit Z, and the configuration's largest frame is
  800 × 600. Banding in dark gradients is real; the 3dfx look answers it with 4×4 dithering, which
  is part of the retro character if the amount is tuned.
- Verdict on the throughput: **this is a 640 × 360 at 60 fps, or 960 × 540 at 30 fps engine, as it
  stands.** Reaching 960 × 540 at 60 fps with lights and particles needs more pixels per clock or a
  higher clock in our own variant. That is changeable (the design is parameterized), but it is work
  and has to fit the Cyclone V.

**What MiSTer integration would take**

The repository's board design is a plain DE10-Nano system (HPS plus its own HDMI controller), not
MiSTer's `sys/` framework. Taking it into the menu-core variant means:

- **Register access:** MiSTer's HPS-to-FPGA path replaces the PCI-like bus the design exposes. The
  register interface itself (Voodoo registers, the command FIFO) can stay.
- **Memory:** the design reads and writes DDR3 through its own Avalon memory backend
  (`De10MemBackend`); in MiSTer that becomes the framework's `DDRAM_*` port, shared with the scaler
  and the rest of the core. An adapter, plus checking bandwidth and latency.
- **Display:** drop its HDMI controller. The scene is written as RGB565 into a buffer in DDR, which
  MiSTer's scaler can already show: Main's `video.cpp` defines an RGB565 framebuffer format and
  sets base address, size and stride by SPI. A 640 × 360 or 960 × 540 buffer is enlarged to 1080p
  by the scaler for free, without any extra memory traffic. The UI layer problem (crisp 1080p text
  over a low-resolution scene) stays open, see "The layer model".
- **Resources:** both are the same Cyclone V chip (5CSEBA6), but MiSTer's framework takes its share
  and the design's synthesis report is not in the repository. A first synthesis is the answer.
- **Toolchain:** Quartus again, plus Scala tooling for SpinalHDL (the repository uses Nix and
  `scala-cli`); or generate the Verilog once and keep it in our tree.
- **Licence:** CERN-OHL-W is reciprocal for the covered source files: if we modify them and
  distribute a bitstream, the modified source must be published under the same licence. Our own
  additions can stay in separate files, and the GUI stays GPL-3.0. Hardware and software are
  separate works. Not legal advice; confirm before shipping.
- **Maintenance:** a one-person upstream project. We would pin a commit, as with Main.

**What we take from it (inspiration, not a base)**

1. **The shape of the pipeline.** A small fixed-function engine is enough for this look: triangle
   setup by edge functions, Gouraud colour, perspective-correct bilinear texturing, Z, alpha and
   additive blend, fog, dither. The feature list above is the checklist for our own engine's scope.
2. **A register-level model.** Programming the engine through a command FIFO and a few registers,
   with the CPU doing transform and lighting, is a proven split. Our command ring (blitter) grows
   into the same idea, with our own commands.
3. **The way it is verified.** A software reference model, recorded command traces replayed against
   model and simulation, pixel comparison. We adopt the method, not the code.
4. **Its numbers as a sanity check.** About 40 Mpixel/s and 270 Ktri/s on the same chip tell us what
   a one-pixel-per-clock design delivers, and why our budgets target a low scene resolution.
5. **The retro character** as a design direction: RGB565 or 8-bit with ordered dither, bilinear
   textures, fog, a low-resolution scene enlarged by the scaler.
6. **Possible borrowing, case by case:** ideas for the DDR masters, texture fill cache and
   framebuffer write path. Anything copied keeps its licence (CERN-OHL-W 2.0: modified covered files
   are published under it; our own files and the GUI are unaffected; not legal advice).

What we do **not** do: adopt its register map, run Glide or DOS software on it, or let its limits
(RGB565 only, 800 × 600, one texture unit) set ours.

### Steps (decided direction)

| Step | Content | Go when |
| --- | --- | --- |
| Z0 | The Fancy Screensaver and benchmark on the CPU renderer (no FPGA tools needed) | numbers exist |
| Goal 2 | The depth scene on a C++ reference model on the Mac: slab covers, tilt, back lights, lit particles; at 640 × 360 and 960 × 540, with the colour depth and dither of the retro look | the owner approves the look |
| P0 to P4 | The blitter proof of concept (above), designed so its blocks are reused by the triangle engine | success criteria of the proof of concept |
| T1 to T4 | Triangle engine, Z, additive blend, fog, particles; integration (see the roadmap above) | as listed there |

The proof of concept stays as specified. The only change from the Voodoo evaluation: the pixel
budgets and the retro look inform Goal 2.

### Verification before hardware

As with the blitter, a **C++ reference model** comes first: a small software rasterizer for exactly
the pipeline above (transform, vertex lighting, edge-function triangles, perspective-correct bilinear
texturing, Z, additive and alpha blend, fog). It runs on the Mac and serves three purposes:

1. **Look development.** The depth scene is designed and tuned on the Mac, with real box art, before
   any HDL exists. If the look does not convince on the model, no hardware is needed.
2. **Budgets.** It counts triangles, pixels and overdraw per frame, turning the estimates above into
   numbers.
3. **Bit-exact oracle.** The HDL simulation is compared against the model, as for the blitter.

### Roadmap beyond the proof of concept

| Step | Content | Go when |
| --- | --- | --- |
| Goal 2 | **Depth scene on the reference model** (Mac): slab covers, tilt, back lights, lit particles, halos; flat CPU look as the comparison; counters for triangles, pixels and overdraw | the look is approved by the owner; budgets fit the estimates |
| T0 | Proof of concept (Z0, P0 to P4) judged; layer model decided (resolve pass or scan-out) | proof-of-concept success criteria met |
| T1 | Triangle engine: edge-function rasterizer, Gouraud, bilinear texture, alpha; flat-shaded then textured slabs; model equals HDL | slab with box art on the device, matches the model |
| T2 | Z buffer, additive blend, fog, particles and halos as sprites; layer composition | the Goal 2 scene runs on the device |
| T3 | Performance: 60 fps at the budgets, tuning of the DDR traffic | p99 ≤ 16.7 ms at 960 × 540, or 1280 × 720 |
| T4 | Integration into the GUI: a `Painter`-adjacent scene interface for the 3D layer, the UI layer, settings, fallback to the flat look | shipped behind a setting, off by default until judged |

### Painter and the framework

`ui::Painter` is a 2D interface and stays one. The 3D layer is a separate **scene interface**
(a list of slabs with textures, lights and particles, per frame), implemented by the reference model,
the hardware engine, and a flat 2D approximation on the CPU renderer. Screens describe what they want
in the scene (cover positions, focus), not how it is drawn. This keeps the rule that components do
not know their renderer.

### Risks specific to the final goal

- **Fill rate and bandwidth** decide the resolution; 960 × 540 enlarged is softer than native. The
  UI stays crisp because it is a separate layer, but covers and glows are soft by nature.
- **Banding** in dark gradients if the engine works in 16 bit.
- **Effort.** A triangle engine with perspective-correct texturing and Z is a real hardware project,
  well beyond the blitter. The staged path (blitter first, model first) is meant to find out
  cheaply whether it is worth it.
- **Look versus calm.** The motion budget and the readability rules above must hold on a real
  screen at living-room distance; to judge on the device, not on the Mac alone.
- **Two looks to maintain.** The flat CPU look stays the reference and the fallback.
