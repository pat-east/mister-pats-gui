// Host runner of the rendering benchmark: the Fancy Screensaver scene on the CPU renderer (docs/GPU.md).
//
//   ui-bench [--out DIR] [--width 1920 --height 1080] [--seconds-scale 1.0] [--no-overlay] [--png] [--covers 16]
//
// Writes DIR/bench.csv (one row per load step) and, with --png, a screenshot of each step's last frame. On the Mac
// the numbers only show that the benchmark runs and that its scene is identical from run to run (the hash column);
// the device's numbers come from the same code started by the host (`--saver-bench`, a later step).

#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ui-framework/bench/Bench.h"
#include "ui-framework/bench/FancyScene.h"
#include "ui-framework/platform/host/PngWriter.h"
#include "ui-framework/render/soft/SoftPainter.h"

using namespace ui;

static bool loadFonts(Font &regular, Font &bold) {
    std::vector<std::string> r, b;
    if (const char *e = std::getenv("UI_FONT_REGULAR")) r.push_back(e);
    if (const char *e = std::getenv("UI_FONT_BOLD")) b.push_back(e);
    r.push_back("/System/Library/Fonts/Supplemental/Arial.ttf");
    b.push_back("/System/Library/Fonts/Supplemental/Arial Bold.ttf");
    r.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    b.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");
    const bool okR = regular.load(r);
    const bool okB = bold.load(b);
    return okR && okB;
}

int main(int argc, char **argv) {
    std::string out = "build/bench-out";
    int width = 1920, height = 1080, covers = 16;
    bool png = false;
    bench::Options options;
    options.renderer = "soft";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--width" && i + 1 < argc) width = std::atoi(argv[++i]);
        else if (a == "--height" && i + 1 < argc) height = std::atoi(argv[++i]);
        else if (a == "--seconds-scale" && i + 1 < argc) options.secondsScale = float(std::atof(argv[++i]));
        else if (a == "--covers" && i + 1 < argc) covers = std::atoi(argv[++i]);
        else if (a == "--no-overlay") options.overlay = false;
        else if (a == "--png") png = true;
        else {
            std::fprintf(stderr, "unknown argument: %s\n"
                                 "usage: ui-bench [--out DIR] [--width W --height H] [--seconds-scale S] [--no-overlay] [--png] [--covers N]\n",
                         a.c_str());
            return 2;
        }
    }
    if (width <= 0 || height <= 0 || covers <= 0 || options.secondsScale <= 0) {
        std::fprintf(stderr, "invalid size, cover count or scale\n");
        return 2;
    }
    mkdir(out.c_str(), 0755);

    Font regular, bold;
    if (!loadFonts(regular, bold)) std::fprintf(stderr, "note: no TrueType font found, using the built-in face\n");

    Canvas canvas(width, height);
    SoftPainter painter(canvas, regular, bold);
    const bench::SceneAssets assets = bench::makeAssets(covers, 245);   // 245: the Games grid's prepared box-art size
    bench::FancyScene scene(width, height, assets);
    const std::vector<bench::Step> steps = bench::defaultSteps();

    std::printf("Fancy Screensaver benchmark: %dx%d, %zu steps, %.1f s of scene time each x %.2f\n", width, height, steps.size(),
                double(steps.front().seconds), double(options.secondsScale));

    const std::vector<bench::StepResult> results = bench::run(
        canvas, painter, scene, steps, options, nullptr,
        [&](int index, const bench::StepResult &r, const Canvas &c) {
            std::printf("  step %d/%zu done: %s  %.2f ms/frame\n", index + 1, steps.size(), r.label.c_str(), r.meanMs);
            if (png) {
                const std::string path = out + "/step-" + std::to_string(index + 1) + ".png";
                if (!writePng(c, path)) std::fprintf(stderr, "cannot write %s\n", path.c_str());
            }
        });

    bench::printReport(results, options, width, height);
    const std::string csv = out + "/bench.csv";
    if (!bench::writeCsv(csv, results, options, width, height)) {
        std::fprintf(stderr, "cannot write %s\n", csv.c_str());
        return 1;
    }
    std::printf("wrote %s\n", csv.c_str());
    return 0;
}
