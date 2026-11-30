#include "app/settings/system/MainProgramPages.h"

#include <memory>

#include "app/settings/StandardPages.h"

namespace patsgui {
namespace mainprogram {
namespace {

using Phase = MainProgramState::Phase;

std::unique_ptr<SettingsPage> page(SettingsPage *p) { return std::unique_ptr<SettingsPage>(p); }

void showOutcome(MainProgramService *s, PageStack &stack);

void pushInstall(MainProgramService *s, PageStack &pages) {
    ProgressSpec spec;
    spec.header = ui::Text::key("settings.system.main.header");
    spec.title = ui::Text::key("settings.system.main.installing.title");
    spec.status = ui::Text::key("settings.system.main.installing.status");
    spec.cancellable = true;
    spec.onCancel = [s](PageStack &stack) {
        s->cancel();
        stack.toast(ui::Text::key("settings.system.main.stopped"));
    };
    spec.onLeave = [s]() { if (s->state().phase == Phase::Installing) s->cancel(); };
    std::unique_ptr<ProgressPage> progress(new ProgressPage(spec));
    progress->onUpdate = [s](ProgressPage &p, PageStack &stack) {
        const MainProgramState st = s->state();
        if (st.phase == Phase::Installing) { p.setFraction(st.fraction); return; }
        showOutcome(s, stack);
    };
    pages.push(page(progress.release()));
}

void showOutcome(MainProgramService *s, PageStack &stack) {
    const MainProgramState st = s->state();
    ResultSpec r;
    r.title = ui::Text::key("settings.system.main.header");
    switch (st.phase) {
    case Phase::Current:
        r.kind = ResultSpec::Done;
        r.status = ui::Text::key("settings.system.main.current.status");
        r.body = ui::Text::data(ui::format(st.restartRequired ? "settings.system.main.current.bodyRestart" : "settings.system.main.current.body", {st.latestTag}));
        break;
    case Phase::Available: {
        ConfirmSpec confirm;
        confirm.title = ui::Text::key("settings.system.main.confirm.title");
        confirm.body = ui::Text::data(ui::format("settings.system.main.confirm.body", {st.latestTag}));
        confirm.confirmHint = ui::Text::key("settings.system.main.confirm.install");
        confirm.onConfirm = [s](PageStack &stack2) { if (s->startInstall()) pushInstall(s, stack2); };
        stack.replace(page(new ConfirmPage(confirm)));
        return;
    }
    case Phase::Done:
        r.kind = ResultSpec::Done;
        if (st.installedNow) {
            r.status = ui::Text::key("settings.system.main.done.status");
            r.body = ui::Text::data(ui::format("settings.system.main.done.body", {st.latestTag}));
        } else {
            r.status = ui::Text::key("settings.system.main.current.status");
            r.body = ui::Text::data(ui::format("settings.system.main.current.body", {st.latestTag}));
        }
        break;
    case Phase::Failed:
        r.kind = ResultSpec::Error;
        r.title = ui::Text::key("settings.system.main.failed.title");
        {
            std::string sentence = st.message.empty() ? ui::Catalog::get().tr("settings.system.main.failed.body") : st.message;
            if (!sentence.empty() && sentence.back() != '.') sentence += '.';   // the host's words may come without the full stop
            r.body = ui::Text::data(sentence + " " + ui::Catalog::get().tr("settings.system.main.failed.unchanged"));
        }
        r.whatToDo = ui::Text::key("settings.system.main.failed.todo");
        r.details = ui::Text::data(st.detail);
        r.onRetry = [s](PageStack &stack2) { stack2.pop(); openMainProgram(*s, stack2); };
        break;
    case Phase::Idle:           // stopped: just close
    case Phase::Checking:
    case Phase::Installing:
        stack.pop();
        return;
    }
    stack.replace(page(new ResultPage(r)));
}

}  // namespace

void openMainProgram(MainProgramService &svc, PageStack &pages) {
    MainProgramService *s = &svc;
    const Phase phase = s->state().phase;
    if (phase == Phase::Installing) { pushInstall(s, pages); return; }
    if (phase != Phase::Checking) s->startCheck();
    ProgressSpec spec;
    spec.header = ui::Text::key("settings.system.main.header");
    spec.title = ui::Text::key("settings.system.main.checking.title");
    spec.status = ui::Text::key("settings.system.main.checking.status");
    spec.cancellable = true;
    spec.onCancel = [s](PageStack &) { s->cancel(); };
    spec.onLeave = [s]() { if (s->state().phase == Phase::Checking) s->cancel(); };
    std::unique_ptr<ProgressPage> progress(new ProgressPage(spec));
    progress->onUpdate = [s](ProgressPage &, PageStack &stack) {
        if (s->state().phase == Phase::Checking) return;
        showOutcome(s, stack);
    };
    pages.push(page(progress.release()));
}

std::string valueText(const MainProgramState &st) {
    auto &c = ui::Catalog::get();
    if (st.restartRequired && st.phase != Phase::Installing && st.phase != Phase::Checking) return c.tr("settings.system.main.value.restart");
    switch (st.phase) {
    case Phase::Idle: return c.tr("settings.system.main.value.notChecked");
    case Phase::Checking: return c.tr("settings.system.main.value.checking");
    case Phase::Current: return c.tr("settings.system.main.value.current");
    case Phase::Available: return c.tr("settings.system.main.value.available");
    case Phase::Installing: return c.tr("settings.system.main.value.installing");
    case Phase::Done: return c.tr("settings.system.main.value.restart");
    case Phase::Failed: return c.tr("settings.system.main.value.failed");
    }
    return std::string();
}

void registerMainProgramStrings(ui::Catalog &c) {
    const char *const E = "\xE2\x80\xA6";
    c.set("settings.system.main.header", "MiSTer Main");
    c.set("settings.system.main.value.notChecked", "Not checked");
    c.set("settings.system.main.value.checking", std::string("Checking") + E);
    c.set("settings.system.main.value.current", "Up to date");
    c.set("settings.system.main.value.available", "Update available");
    c.set("settings.system.main.value.installing", std::string("Installing") + E);
    c.set("settings.system.main.value.restart", "Restart to use it");
    c.set("settings.system.main.value.failed", "Failed");
    c.set("settings.system.main.checking.title", "Checking MiSTer Main");
    c.set("settings.system.main.checking.status", std::string("Asking GitHub for the newest release") + E);
    c.set("settings.system.main.current.status", "Up to date");
    c.set("settings.system.main.current.body", "The MiSTer Main on this device is the one of the newest release ({1}).");
    c.set("settings.system.main.current.bodyRestart", "The newest MiSTer Main ({1}) is installed. Restart the MiSTer to use it.");
    c.set("settings.system.main.confirm.title", "Install the newest MiSTer Main");
    c.set("settings.system.main.confirm.body",
          "Replace the MiSTer Main on this device with the one of the newest release ({1})? The current one is kept as a backup (MiSTer_gui.previous). A restart is needed afterwards.");
    c.set("settings.system.main.confirm.install", "Install");
    c.set("settings.system.main.installing.title", "Installing MiSTer Main");
    c.set("settings.system.main.installing.status", std::string("Downloading and checking") + E);
    c.set("settings.system.main.stopped", "Stopped. The MiSTer Main on this device is unchanged.");
    c.set("settings.system.main.done.status", "Installed");
    c.set("settings.system.main.done.body", "The MiSTer Main of {1} is installed. Restart the MiSTer to use it (Settings > System > Reboot MiSTer).");
    c.set("settings.system.main.failed.title", "Could not update the MiSTer Main");
    c.set("settings.system.main.failed.body", "The newest MiSTer Main could not be checked or installed.");
    c.set("settings.system.main.failed.unchanged", "The MiSTer Main on this device is unchanged.");
    c.set("settings.system.main.failed.todo", "Try again in a moment. If it keeps failing, check the internet connection.");
}

}  // namespace mainprogram
}  // namespace patsgui
