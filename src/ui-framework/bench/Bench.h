// Frame-time measurement for the rendering benchmark (docs/GPU.md, "Measurement").
//
// Renderer-independent: the runner drives a FancyScene through any Painter and an optional present callback, and
// measures how long each frame takes, unsynchronized (no sleeping, no vertical sync), so the true frame time shows.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ui-framework/bench/FancyScene.h"
#include "ui-framework/render/soft/Canvas.h"

namespace ui {
namespace bench {

// What one step of the scenario measured.
struct StepResult {
    std::string label;
    Load load;
    int frames = 0;
    double meanMs = 0, p50Ms = 0, p95Ms = 0, p99Ms = 0, worstMs = 0;
    double fps = 0;              // 1000 / mean, unsynchronized
    double missedPct = 0;        // share of frames longer than 16.7 ms (a 60 Hz deadline)
    double sceneMs = 0, renderMs = 0, overlayMs = 0, presentMs = 0;   // mean per frame
    double cpuBusy = 0;          // process CPU time over wall time during the step: 1.0 = one core fully busy
    uint64_t hash = 0;           // of the last frame of the step before the overlay: the scene's identity
    bool truncated = false;      // the run was stopped (time limit or stop flag) before the step's planned frames
    double wallStart = 0, wallEnd = 0;   // seconds since the Unix epoch: lets a monitor's samples be matched to the step
};

struct Options {
    float secondsScale = 1.0f;   // multiplies every step's duration
    int warmupFrames = 30;       // run before the first step, not measured
    bool overlay = true;         // the statistics text, drawn by the CPU as the last step of a frame
    std::string renderer;        // a name for the report ("soft", "blitter", ...)
    double maxWallSeconds = 0;   // hard time limit for the whole run, warm-up included; 0 = none
    const volatile int *stopFlag = nullptr;   // set non-zero (a signal handler) to end the run after the current frame
};

// Called after each step, outside the timed region: `canvas` holds the step's last frame without the overlay.
using StepDone = std::function<void(int index, const StepResult &result, const Canvas &canvas)>;
// Called once per frame inside the timed region, after the frame is drawn (the host's framebuffer present).
using PresentFn = std::function<void(const Canvas &)>;

// Runs the scenario. `painter` draws into `canvas`; `scene` is reset to each step's load.
std::vector<StepResult> run(Canvas &canvas, Painter &painter, FancyScene &scene, const std::vector<Step> &steps,
                            const Options &options, const PresentFn &present, const StepDone &done);

// Hash of the canvas pixels (FNV-1a, 64 bit).
uint64_t hashCanvas(const Canvas &canvas);

// One line per step on stdout, as a table.
void printReport(const std::vector<StepResult> &results, const Options &options, int width, int height);

// The report as CSV (header plus one row per step). Returns false when the file cannot be written.
bool writeCsv(const std::string &path, const std::vector<StepResult> &results, const Options &options, int width, int height);

}  // namespace bench
}  // namespace ui
