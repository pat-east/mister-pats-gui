#include "bridge/HostScreens.h"
#include "bridge/LineSqueeze.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include "ButtonLabels.h"
#include "Console.h"
#include "Framebuffer.h"
#include "Image.h"
#include "Preferences.h"
#include "SplashImage.h"
#include "app/Look.h"
#include "bridge/ImageConvert.h"
#include "bridge/LookBridge.h"
#include "ui-framework/core/Image.h"
#include "ui-framework/kit/Components.h"
#include "ui-framework/render/soft/SoftPainter.h"

namespace HostScreens {

namespace {

// The framework theme and the two fonts for the look the preferences describe.
struct Look {
    ui::Theme theme;
    ui::Font regular;
    ui::Font bold;
    Look(int width, int height, const Preferences &preferences) : theme(width, height) {
        const patsgui::LookSettings look = classicLook(preferences);
        patsgui::applyLook(theme, look);
        patsgui::applyLookFonts(regular, bold, look);
    }
};

// A directory read on each present USB slot, spread out over the splash instead of fired all at once — see ImageCache's
// note on the same drive losing an early, un-paced read. Whichever slots are not actually populated just fail to open and
// cost nothing.
void warmUpNextDrive(int &index) {
    char path[16];
    std::snprintf(path, sizeof(path), "/media/usb%d", index % 6);
    ++index;

    if (DIR *dir = opendir(path)) {
        readdir(dir);
        closedir(dir);
    }
}

int64_t nowMilliseconds() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Greedy word wrap: the modal's message is free-form (a file path, a system name) and short, and Font has elide() for
// shortening one line, not wrapping several.
std::vector<std::string> wrap(ui::Font &font, const std::string &text, int size, int maxWidth) {
    std::vector<std::string> lines;
    std::istringstream words(text);
    std::string word, line;

    while (words >> word) {
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (font.measure(candidate, size) <= maxWidth || line.empty()) {
            line = candidate;
        } else {
            lines.push_back(line);
            line = word;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

std::string lastCrashSummary() {
    const char *path = "/media/fat/mister-pat/logs/crash.log";
    const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return "Crash details are unavailable.";
    struct stat info {};
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        close(fd);
        return "Crash details are unavailable.";
    }
    FILE *input = fdopen(fd, "r");
    if (!input) {
        close(fd);
        return "Crash details are unavailable.";
    }
    constexpr long kTailBytes = 8192;
    if (info.st_size > kTailBytes) {
        if (fseek(input, -kTailBytes, SEEK_END) != 0) {
            fclose(input);
            return "Crash details are unavailable.";
        }
        char discard[1024];
        if (!fgets(discard, sizeof(discard), input)) {
            fclose(input);
            return "Crash details are unavailable.";
        }
    }
    std::string line, last;
    char buffer[1024];
    while (fgets(buffer, sizeof(buffer), input)) {
        line += buffer;
        if (line.size() > 4096) line.resize(4096);
        if (line.find('\n') != std::string::npos) {
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
            if (!line.empty()) last = line;
            line.clear();
        }
    }
    if (!line.empty()) last = line;
    fclose(input);
    if (last.empty()) return "Crash details are unavailable.";
    const size_t pid = last.find(" pid=");
    if (pid != std::string::npos) last.resize(pid);
    const size_t relaunch = last.find(" auto_relaunch=");
    if (relaunch != std::string::npos) last.resize(relaunch);
    if (last.compare(0, 25, "std::terminate backtrace:") == 0) {
        const size_t exception = last.find(" exception=");
        if (exception != std::string::npos) last = "C++ terminate:" + last.substr(exception + 11);
    } else if (last.compare(0, 18, "uncaught exception") == 0) {
        const size_t backtrace = last.find(" backtrace:");
        if (backtrace != std::string::npos) last.resize(backtrace);
    }
    return last;
}

void drawCrash(Framebuffer &framebuffer, int exitStatus) {
    const Preferences preferences;   // the defaults: the crash screen must not depend on files that may be what failed
    Look look(framebuffer.width(), framebuffer.height(), preferences);
    const ui::Theme &theme = look.theme;
    const ui::Palette &palette = theme.palette;
    ui::Canvas canvas(framebuffer.width(), framebuffer.height());
    canvas.verticalGradient(canvas.bounds(), palette.background, palette.backgroundLo);

    const int cardWidth = std::min(theme.px(980), canvas.width() - theme.px(48));
    const int cardHeight = std::min(theme.px(590), canvas.height() - theme.px(48));
    const ui::Rect card{(canvas.width() - cardWidth) / 2, (canvas.height() - cardHeight) / 2, cardWidth, cardHeight};
    const ui::Color shadow = ui::Color::rgb(0x000000);

    canvas.dropShadow(card, theme.px(24), theme.px(12), shadow.withAlpha(90));
    canvas.fillRoundedRect(card, theme.px(18), palette.surface);
    canvas.fillRoundedRect({card.x, card.y, card.w, theme.px(6)}, theme.px(3), palette.warning);

    const int iconSize = theme.px(74);
    const ui::Rect icon{canvas.width() / 2 - iconSize / 2, card.y + theme.px(48), iconSize, iconSize};
    canvas.strokeRoundedRect(icon, theme.px(18), theme.px(3), palette.warning);
    look.bold.drawCentered(canvas, icon, "!", theme.px(48), palette.warning);

    const int innerWidth = card.w - theme.px(96);
    const int innerX = card.x + (card.w - innerWidth) / 2;
    look.bold.drawCentered(canvas, {innerX, icon.bottom() + theme.px(28), innerWidth, theme.px(58)},
                           "GUI STOPPED AFTER AN ERROR", theme.px(36), palette.textPrimary);
    look.regular.drawCentered(canvas, {innerX, icon.bottom() + theme.px(102), innerWidth, theme.px(36)},
                              "It will not restart automatically.", theme.px(22), palette.textMuted);
    look.bold.drawCentered(canvas, {innerX, icon.bottom() + theme.px(148), innerWidth, theme.px(36)},
                           "Please restart your MiSTer manually.", theme.px(22), palette.textPrimary);

    char status[64];
    std::snprintf(status, sizeof(status), "EXIT STATUS: %d", exitStatus);
    const int pillWidth = theme.px(250);
    const ui::Rect pill{canvas.width() / 2 - pillWidth / 2, icon.bottom() + theme.px(210), pillWidth, theme.px(42)};
    canvas.fillRoundedRect(pill, theme.px(12), palette.surfaceHi);
    look.regular.drawCentered(canvas, pill, status, theme.px(17), palette.textMuted);

    look.regular.drawCentered(canvas, {innerX, pill.bottom() + theme.px(22), innerWidth, theme.px(30)},
                              "Crash log (if available): /media/fat/mister-pat/logs/crash.log", theme.px(16),
                              palette.textMuted);
    const int detailSize = theme.px(16);
    const std::string summary = look.regular.elide(lastCrashSummary(), detailSize, innerWidth);
    look.regular.drawCentered(canvas, {innerX, pill.bottom() + theme.px(60), innerWidth, theme.px(34)}, summary,
                              detailSize, palette.textPrimary);

    framebuffer.present(canvas);
}

}  // namespace

void splash(Framebuffer &framebuffer, const Preferences &preferences, int initialWaitMs,
            const std::function<void(const std::function<void(float)> &)> &startupTask) {
    // A 15 kHz screen (240 lines): drawn for twice the lines inside a safe area, then squeezed (bridge/LineSqueeze.h).
    const bool half = framebuffer.height() <= lines240::kMaxFramebufferLines;
    const int drawW = half ? framebuffer.width() - 2 * lines240::kSafeX : framebuffer.width();
    const int drawH = half ? framebuffer.height() * 2 - 2 * lines240::kSafeY : framebuffer.height();
    Look look(drawW, half ? framebuffer.height() * 2 : framebuffer.height(), preferences);

    // /tmp is a RAM disk on a MiSTer (see MediaScraper's kTempImage) — writing the embedded bytes out is just to reuse
    // Image::load()'s JPEG decoder, not a real disk access.
    const char *tempPath = "/tmp/mister-pat-splash.jpg";
    if (FILE *out = std::fopen(tempPath, "wb")) {
        std::fwrite(splash_image::kData, 1, splash_image::kSize, out);
        std::fclose(out);
    }
    ui::ImagePtr logo;
    if (ImagePtr decoded = Image::load(tempPath)) logo = toUiImage(*decoded);
    unlink(tempPath);

    ui::Canvas canvas(drawW, drawH);
    ui::Canvas squeezed(half ? framebuffer.width() : 1, half ? framebuffer.height() : 1);
    std::vector<uint32_t> squeezeBuffer;
    ui::SoftPainter painter(canvas, look.regular, look.bold);
    const int64_t startedAt = nowMilliseconds();
    const int64_t waitEndsAt = startedAt + std::max(0, initialWaitMs);

    int driveIndex = 0;
    int64_t nextWarmupAt = startedAt;

    // The bar: the drive settle wait fills the first tenth, the startup task the rest. The task runs on a thread of its own so the bar keeps moving.
    constexpr float kWaitShare = 0.10f;
    std::atomic<float> reported{0.0f};      // the task's own 0..1
    std::atomic<int64_t> reportedAt{startedAt};
    std::atomic<bool> taskDone{false};
    std::thread worker;
    bool taskStarted = false;
    float shown = 0.0f;                     // what the bar shows; only ever grows
    int64_t lastFrame = startedAt;
    int64_t doneAt = 0;

    int64_t now = startedAt;
    for (;;) {
        if (now >= waitEndsAt && !taskStarted) {
            taskStarted = true;
            worker = std::thread([&] {
                if (startupTask) startupTask([&](float p) {
                    reported = std::max(reported.load(), std::min(1.0f, std::max(0.0f, p)));
                    reportedAt = nowMilliseconds();
                });
                taskDone = true;
            });
        }

        const float dt = std::max(0.0f, float(now - lastFrame) / 1000.0f);
        lastFrame = now;
        float goal;
        if (!taskStarted) {
            goal = kWaitShare * (initialWaitMs > 0 ? std::min(1.0f, float(now - startedAt) / float(initialWaitMs)) : 1.0f);
        } else if (taskDone) {
            goal = 1.0f;
            if (!doneAt) doneAt = now;
        } else {
            // Between two reports the bar creeps on, slower and slower, by at most 8% of the bar (the next report corrects it).
            const float quiet = float(now - reportedAt.load()) / 1000.0f;
            const float creep = 0.08f * (1.0f - std::exp(-quiet / 2.0f));
            goal = std::min(0.97f, kWaitShare + (1.0f - kWaitShare) * reported.load() + creep);
        }
        // An exponential ease towards the goal; a little faster once the task is over so the end does not drag.
        const float tau = taskDone ? 0.10f : 0.30f;
        shown = std::max(shown, shown + (goal - shown) * (1.0f - std::exp(-dt / tau)));
        if (taskDone && goal - shown < 0.004f) shown = 1.0f;

        ui::drawSplash(painter, look.theme, logo.get(), std::min(1.0f, shown), std::string());
        if (half) {
            squeezed.fillRect(squeezed.bounds(), ui::Color::rgb(0x000000));
            lines240::squeeze(canvas, squeezed, canvas.bounds(), squeezeBuffer);
            framebuffer.present(squeezed);
        } else {
            framebuffer.present(canvas);
        }

        if (now >= nextWarmupAt) {
            warmUpNextDrive(driveIndex);
            nextWarmupAt = now + 250;
        }

        if (taskDone && shown >= 1.0f && now >= waitEndsAt) break;
        usleep(16000);
        now = nowMilliseconds();
    }
    if (worker.joinable()) worker.join();
}

void drawError(ui::Canvas &canvas, const ui::Theme &theme, ui::Font &regular, ui::Font &bold, const std::string &title,
               const std::string &message) {
    const ui::Palette &palette = theme.palette;
    const ui::Rect area = canvas.bounds();
    const ui::Color shadow = ui::Color::rgb(0x000000);
    canvas.fillRect(area, shadow.withAlpha(150));

    const int bodySize = theme.size(ui::TextRole::Body);
    const int headingSize = theme.size(ui::TextRole::Heading);
    const int smallSize = theme.size(ui::TextRole::Small);
    const int radius = theme.px(10);

    const int panelWidth = std::min(theme.px(620), area.w - theme.px(80));
    const int textWidth = panelWidth - 2 * theme.px(36);

    const std::vector<std::string> lines = wrap(regular, message, bodySize, textWidth);
    const int lineHeight = regular.lineHeight(bodySize);

    const int panelHeight = theme.px(36) * 2 + regular.lineHeight(headingSize) + theme.px(20) +
                            int(lines.size()) * lineHeight + theme.px(28) + regular.lineHeight(smallSize);

    const ui::Rect panel{area.x + (area.w - panelWidth) / 2, area.y + (area.h - panelHeight) / 2, panelWidth,
                         panelHeight};

    canvas.dropShadow(panel, radius, theme.px(24), shadow.withAlpha(140));
    canvas.fillRoundedRect(panel, radius, palette.surfaceHi);
    canvas.strokeRoundedRect(panel, radius, theme.px(2), palette.warning.withAlpha(160));

    int y = panel.y + theme.px(36);
    bold.draw(canvas, panel.x + theme.px(36), y, title, headingSize, palette.warning);
    y += regular.lineHeight(headingSize) + theme.px(20);

    for (const std::string &line : lines) {
        regular.draw(canvas, panel.x + theme.px(36), y, line, bodySize, palette.textPrimary);
        y += lineHeight;
    }

    y += theme.px(28);
    regular.draw(canvas, panel.x + theme.px(36), y, formatButtonLabels("A / B  Dismiss"), smallSize, palette.textMuted);
}

int crash(int exitStatus) {
    ConsoleGuard console;
    console.acquire();

    Framebuffer framebuffer;
    if (!framebuffer.open()) {
        std::fprintf(stderr, "GUI stopped after an error (exit status %d). Restart MiSTer manually.\n", exitStatus);
        for (;;) pause();
    }

    try {
        drawCrash(framebuffer, exitStatus);
    } catch (...) {
        // Keep the framebuffer usable even if drawing the polished panel runs out of memory.
        ui::Canvas fallback(framebuffer.width(), framebuffer.height());
        ui::Font bold, regular;
        bold.load(std::vector<std::string>());
        regular.load(std::vector<std::string>());
        const ui::Color background = ui::Color::rgb(0x0B0D14);
        fallback.clear(background);
        bold.drawCentered(fallback, {0, framebuffer.height() / 3, framebuffer.width(), 64}, "GUI STOPPED AFTER AN ERROR", 30,
                          ui::Color::rgb(0xFFFFFF));
        regular.drawCentered(fallback, {0, framebuffer.height() / 2, framebuffer.width(), 48},
                             "Restart your MiSTer manually.", 20, ui::Color::rgb(0x9AA4C0));
        framebuffer.present(fallback);
    }

    // The parent launcher has set a RAM-only pause marker. Leave this frame on screen and wait without polling or writing
    // to storage until the user reboots the MiSTer.
    for (;;) pause();
}

}  // namespace HostScreens
