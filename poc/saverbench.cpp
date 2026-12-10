// Device runner of the rendering benchmark (docs/GPU.md): the Fancy Screensaver scene through the CPU renderer,
// optionally presented to the Linux framebuffer, with the real present cost in every frame's time.
//
// A development tool, like the other programs in poc/: not part of the GUI, never in a release, never started by
// the GUI. Build:  make build/poc/saverbench  (statically linked ARM binary). Run it by hand, see docs/GPU.md.
//
//   saverbench [--present none|fb] [--fb /dev/fb0] [--csv FILE] [--seconds-scale S] [--max-seconds T]
//              [--covers N] [--no-overlay] [--no-restore]
//
// --present fb draws on the television. The program saves the framebuffer's contents first and puts them back
// when it ends (also on Ctrl-C, SIGTERM and at the time limit), so the GUI's picture is there afterwards.
// --max-seconds is a hard limit for the whole run; the default is 120.

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include <unistd.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "Framebuffer.h"
#include "ui-framework/bench/Bench.h"
#include "ui-framework/bench/FancyScene.h"
#include "ui-framework/render/soft/SoftPainter.h"

static volatile int g_stop = 0;
static void onSignal(int) { g_stop = 1; }

// The framebuffer's pixels, kept so that they can be put back.
class FbBackup {
public:
    bool save(const std::string &device) {
        fd_ = ::open(device.c_str(), O_RDWR | O_CLOEXEC);
        if (fd_ < 0) return false;
        fb_fix_screeninfo fix{};
        fb_var_screeninfo var{};
        if (ioctl(fd_, FBIOGET_FSCREENINFO, &fix) < 0 || ioctl(fd_, FBIOGET_VSCREENINFO, &var) < 0) return false;
        size_ = size_t(fix.line_length) * var.yres;
        map_ = static_cast<uint8_t *>(mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0));
        if (map_ == MAP_FAILED) { map_ = nullptr; return false; }
        saved_.assign(map_, map_ + size_);
        return true;
    }
    void restore() {
        if (map_ && !saved_.empty()) std::memcpy(map_, saved_.data(), saved_.size());
    }
    ~FbBackup() {
        if (map_) munmap(map_, size_);
        if (fd_ >= 0) ::close(fd_);
    }

private:
    int fd_ = -1;
    uint8_t *map_ = nullptr;
    size_t size_ = 0;
    std::vector<uint8_t> saved_;
};

int main(int argc, char **argv) {
    std::string present = "none", fbDevice = "/dev/fb0", csv = "/tmp/saverbench.csv";
    int covers = 16;
    bool restore = true;
    ui::bench::Options options;
    options.maxWallSeconds = 120;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--present" && i + 1 < argc) present = argv[++i];
        else if (a == "--fb" && i + 1 < argc) fbDevice = argv[++i];
        else if (a == "--csv" && i + 1 < argc) csv = argv[++i];
        else if (a == "--seconds-scale" && i + 1 < argc) options.secondsScale = float(std::atof(argv[++i]));
        else if (a == "--max-seconds" && i + 1 < argc) options.maxWallSeconds = std::atof(argv[++i]);
        else if (a == "--covers" && i + 1 < argc) covers = std::atoi(argv[++i]);
        else if (a == "--no-overlay") options.overlay = false;
        else if (a == "--no-restore") restore = false;
        else {
            std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
            return 2;
        }
    }
    if ((present != "none" && present != "fb") || covers <= 0 || options.secondsScale <= 0) {
        std::fprintf(stderr, "invalid --present, --covers or --seconds-scale\n");
        return 2;
    }

    int width = 1920, height = 1080;
    Framebuffer fb;
    FbBackup backup;
    if (present == "fb") {
        if (!fb.open(fbDevice)) return 1;
        width = fb.width();
        height = fb.height();
        std::printf("framebuffer: %s\n", fb.describe().c_str());
        if (restore && !backup.save(fbDevice)) {
            std::fprintf(stderr, "cannot save the framebuffer's contents; refusing to draw over them (--no-restore overrides)\n");
            return 1;
        }
    }
    struct sigaction sa{};
    sa.sa_handler = onSignal;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    options.stopFlag = &g_stop;
    options.renderer = present == "fb" ? "soft+fb" : "soft";

    ui::Font regular, bold;   // no font files on purpose: the built-in face keeps the overlay independent of the card
    ui::Canvas canvas(width, height);
    ui::SoftPainter painter(canvas, regular, bold);
    const ui::bench::SceneAssets assets = ui::bench::makeAssets(covers, 245);
    ui::bench::FancyScene scene(width, height, assets);
    const std::vector<ui::bench::Step> steps = ui::bench::defaultSteps();

    std::printf("Fancy Screensaver benchmark on the device: %dx%d, present=%s, limit %.0f s, scale %.2f\n", width, height,
                present.c_str(), options.maxWallSeconds, double(options.secondsScale));
    std::fflush(stdout);

    const ui::bench::PresentFn presentFn = present == "fb" ? ui::bench::PresentFn([&](const ui::Canvas &c) { fb.present(c); })
                                                           : ui::bench::PresentFn();
    const std::vector<ui::bench::StepResult> results = ui::bench::run(
        canvas, painter, scene, steps, options, presentFn,
        [&](int index, const ui::bench::StepResult &r, const ui::Canvas &) {
            std::fprintf(stderr, "  step %d/%zu: %s  %.2f ms/frame%s\n", index + 1, steps.size(), r.label.c_str(), r.meanMs,
                         r.truncated ? " (stopped)" : "");
        });

    if (present == "fb" && restore) backup.restore();   // the picture comes back before anything is printed
    ui::bench::printReport(results, options, width, height);
    if (!ui::bench::writeCsv(csv, results, options, width, height)) std::fprintf(stderr, "cannot write %s\n", csv.c_str());
    else std::printf("wrote %s\n", csv.c_str());
    if (g_stop) std::printf("stopped early by a signal\n");
    return 0;
}
