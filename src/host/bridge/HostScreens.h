#pragma once

#include <functional>
#include <string>

#include "ui-framework/kit/Theme.h"
#include "ui-framework/render/soft/Canvas.h"
#include "ui-framework/render/soft/Font.h"

class Framebuffer;
class Preferences;

// The three screens the host draws itself, outside the new GUI's shell: the start splash, the error dialog and the crash
// screen. They draw on the framework's canvas with the framework's theme (the look the user chose) and fonts.
namespace HostScreens {

// Startup screen: first lets storage settle, then runs the startup task before the main UI appears. It stays visible until
// both have completed. Waits for `initialWaitMs` (the first tenth of the bar), then runs `startupTask` on its own thread while the splash keeps drawing.
// The task calls the reporter it is given with how far it is (0..1, as often as it can); the bar eases towards that, creeps on a little between two reports
// and never goes back, so it moves all the way to the end instead of waiting and jumping.
void splash(Framebuffer &framebuffer, const Preferences &preferences, int initialWaitMs,
            const std::function<void(const std::function<void(float)> &)> &startupTask);

// A modal for a failure the user needs to notice and dismiss on purpose (a drive that went away, a launch that could not
// find its game, a scan that failed outright), drawn over `canvas` as it is. Not for routine status (Context::notify).
// Stateless: the host keeps the title and message and routes A/B to dismiss it.
void drawError(ui::Canvas &canvas, const ui::Theme &theme, ui::Font &regular, ui::Font &bold, const std::string &title,
               const std::string &message);

// A stable stop screen after the GUI process has failed. Runs as a fresh process from the launch script, outside the failed
// GUI's worker and teardown paths; never returns (the screen stays until the MiSTer is restarted).
int crash(int exitStatus);

}  // namespace HostScreens
