#include "app/settings/retroachievements/RaPages.h"

#include <memory>

#include "app/settings/StandardPages.h"

namespace patsgui {
namespace retroachievements {
namespace {

std::unique_ptr<SettingsPage> page(SettingsPage *p) { return std::unique_ptr<SettingsPage>(p); }

std::string pointsText(long long score, long long softcore) {
    if (score < 0 && softcore < 0) return std::string();
    return ui::format("settings.retroachievements.points", {std::to_string(score < 0 ? 0 : score),
                                                            std::to_string(softcore < 0 ? 0 : softcore)});
}

std::string sizeText(uint64_t bytes) {
    const uint64_t mb = (bytes + 1024 * 1024 - 1) / (1024 * 1024);
    return std::to_string(mb) + " MB";
}

std::string joinNames(const std::vector<RaCoreEntry> &cores) {
    std::string out;
    for (const RaCoreEntry &c : cores) {
        if (c.status != RaCoreEntry::Status::Missing && c.status != RaCoreEntry::Status::UpdateAvailable) continue;
        if (!out.empty()) out += ", ";
        out += c.name;
    }
    return out;
}

// ---- Sign-in -------------------------------------------------------------------------------------------------

void showLoginResult(RetroAchievementsService *s, PageStack &stack);

void pushSignInProgress(RetroAchievementsService *s, PageStack &pages) {
    ProgressSpec spec;
    spec.header = ui::Text::key("settings.cat.retroachievements");
    spec.title = ui::Text::key("settings.retroachievements.signin.working.title");
    spec.status = ui::Text::key("settings.retroachievements.signin.working.status");
    spec.detail = ui::Text::key("settings.retroachievements.signin.working.detail");
    spec.cancellable = true;
    spec.onCancel = [s](PageStack &) { s->cancelLogin(); };
    spec.onLeave = [s]() { s->cancelLogin(); };     // closed any other way (the GUI left): the request is dropped
    std::unique_ptr<ProgressPage> progress(new ProgressPage(spec));
    progress->onUpdate = [s](ProgressPage &, PageStack &stack) {
        const RaLoginProgress login = s->login();
        if (login.state == RaLoginProgress::State::Working) return;
        showLoginResult(s, stack);
    };
    pages.push(page(progress.release()));
}

void showLoginResult(RetroAchievementsService *s, PageStack &stack) {
    const RaLoginProgress login = s->login();
    ResultSpec r;
    switch (login.state) {
    case RaLoginProgress::State::Done:
        r.kind = ResultSpec::Done;
        r.title = ui::Text::key("settings.cat.retroachievements");
        r.status = ui::Text::key("settings.retroachievements.signin.done.status");
        r.body = ui::Text::data(ui::format("settings.retroachievements.signin.done.body", {login.user, pointsText(login.score, login.softcoreScore)}));
        break;
    case RaLoginProgress::State::Rejected:
        r.kind = ResultSpec::Error;
        r.title = ui::Text::key("settings.retroachievements.signin.rejected.title");
        r.body = ui::Text::key("settings.retroachievements.signin.rejected.body");
        r.whatToDo = ui::Text::key("settings.retroachievements.signin.rejected.todo");
        r.onRetry = [s](PageStack &stack2) { stack2.pop(); openSignIn(*s, stack2); };
        break;
    case RaLoginProgress::State::Unavailable:
        r.kind = ResultSpec::Error;
        r.title = ui::Text::key("settings.retroachievements.signin.offline.title");
        r.body = ui::Text::key("settings.retroachievements.signin.offline.body");
        r.whatToDo = ui::Text::key("settings.retroachievements.signin.offline.todo");
        r.details = ui::Text::data(login.detail);
        r.onRetry = [s](PageStack &stack2) { stack2.pop(); openSignIn(*s, stack2); };
        break;
    case RaLoginProgress::State::Failed:
        r.kind = ResultSpec::Error;
        r.title = ui::Text::key("settings.retroachievements.signin.failed.title");
        r.body = ui::Text::key("settings.retroachievements.signin.failed.body");
        r.whatToDo = ui::Text::key("settings.retroachievements.signin.failed.todo");
        r.details = ui::Text::data(login.detail);
        break;
    case RaLoginProgress::State::Idle:       // cancelled: just close
    case RaLoginProgress::State::Working:
        stack.pop();
        return;
    }
    stack.replace(page(new ResultPage(r)));
}

void pushPasswordEntry(RetroAchievementsService *s, const std::string &user, PageStack &pages) {
    TextInputSpec spec;
    spec.entry.title = ui::Text::key("settings.retroachievements.password.title");
    spec.entry.placeholder = ui::Text::key("settings.retroachievements.password.placeholder");
    spec.entry.masked = true;
    spec.entry.maxLength = 64;
    spec.entry.trim = false;        // a password is taken as typed
    spec.entry.live = false;
    spec.message = ui::Text::key("settings.retroachievements.password.message");
    spec.validate = [](const std::string &value) {
        return value.empty() ? ui::Text::key("settings.retroachievements.password.empty") : ui::Text();
    };
    spec.onSubmit = [s, user](const std::string &value, PageStack &stack) {
        s->startLogin(user, value);
        pushSignInProgress(s, stack);
    };
    pages.push(page(new TextInputPage(spec)));
}

}  // namespace

void openSignIn(RetroAchievementsService &svc, PageStack &pages) {
    RetroAchievementsService *s = &svc;
    TextInputSpec spec;
    spec.entry.title = ui::Text::key("settings.retroachievements.user.title");
    spec.entry.placeholder = ui::Text::key("settings.retroachievements.user.placeholder");
    spec.entry.value = s->account().user;   // starts with the stored name
    spec.entry.masked = false;
    spec.entry.maxLength = 64;
    spec.entry.trim = true;
    spec.entry.live = false;
    spec.message = ui::Text::key("settings.retroachievements.user.message");
    spec.validate = [](const std::string &value) {
        return value.empty() ? ui::Text::key("settings.retroachievements.user.empty") : ui::Text();
    };
    spec.onSubmit = [s](const std::string &value, PageStack &stack) { pushPasswordEntry(s, value, stack); };
    pages.push(page(new TextInputPage(spec)));
}

void openSignOut(RetroAchievementsService &svc, PageStack &pages) {
    RetroAchievementsService *s = &svc;
    ConfirmSpec spec;
    spec.title = ui::Text::key("settings.retroachievements.signout.title");
    spec.body = ui::Text::data(ui::format("settings.retroachievements.signout.body", {s->account().user}));
    spec.confirmHint = ui::Text::key("settings.retroachievements.signout.confirm");
    spec.onConfirm = [s](PageStack &stack) {
        std::string error;
        if (s->signOut(error)) {
            stack.toast(ui::Text::key("settings.retroachievements.signout.done"));
            return;
        }
        ResultSpec failed;
        failed.kind = ResultSpec::Error;
        failed.title = ui::Text::key("settings.retroachievements.signout.failed.title");
        failed.body = ui::Text::key("settings.retroachievements.signout.failed.body");
        failed.details = ui::Text::data(error);
        stack.push(page(new ResultPage(failed)));
    };
    pages.push(page(new ConfirmPage(spec)));
}

void openApiKey(RetroAchievementsService &svc, PageStack &pages) {
    RetroAchievementsService *s = &svc;
    TextInputSpec spec;
    spec.entry.title = ui::Text::key("settings.retroachievements.apikey.title");
    spec.entry.placeholder = ui::Text::key("settings.retroachievements.apikey.placeholder");
    spec.entry.masked = true;
    spec.entry.maxLength = 64;
    spec.entry.trim = true;
    spec.entry.live = false;
    spec.message = ui::Text::key("settings.retroachievements.apikey.message");
    spec.onSubmit = [s](const std::string &value, PageStack &stack) {
        if (!s->saveApiKey(value)) {
            ResultSpec failed;
            failed.kind = ResultSpec::Error;
            failed.title = ui::Text::key("settings.retroachievements.apikey.failed.title");
            failed.body = ui::Text::key("settings.retroachievements.apikey.failed.body");
            failed.whatToDo = ui::Text::key("settings.retroachievements.apikey.failed.todo");
            stack.push(page(new ResultPage(failed)));
            return;
        }
        if (value.empty()) { stack.toast(ui::Text::key("settings.retroachievements.apikey.removed")); return; }
        // The key is tried at once (one request: the profile), so a wrong letter typed with the controller shows up here and not later in the tab.
        s->refreshProfile(true);
        ProgressSpec check;
        check.header = ui::Text::key("settings.cat.retroachievements");
        check.title = ui::Text::key("settings.retroachievements.apikey.checking.title");
        check.status = ui::Text::key("settings.retroachievements.apikey.checking.status");
        check.cancellable = false;
        std::unique_ptr<ProgressPage> progress(new ProgressPage(check));
        progress->onUpdate = [s](ProgressPage &, PageStack &st) {
            const RaProfile profile = s->profile();
            if (profile.state == RaProfile::State::Loading || profile.state == RaProfile::State::Idle) return;
            ResultSpec r;
            if (profile.state == RaProfile::State::Ready) {
                r.kind = ResultSpec::Done;
                r.title = ui::Text::key("settings.cat.retroachievements");
                r.status = ui::Text::key("settings.retroachievements.apikey.ok.status");
                r.body = ui::Text::key("settings.retroachievements.apikey.ok.body");
            } else {
                r.kind = ResultSpec::Error;
                r.title = ui::Text::key("settings.retroachievements.apikey.rejected.title");
                r.body = ui::Text::data(profile.message.empty() ? ui::Catalog::get().tr("settings.retroachievements.apikey.rejected.body") : profile.message + " " + ui::Catalog::get().tr("settings.retroachievements.apikey.kept"));
                r.whatToDo = ui::Text::key("settings.retroachievements.apikey.rejected.todo");
                r.details = ui::Text::data(profile.detail);
                r.onRetry = [s](PageStack &st2) { st2.pop(); openApiKey(*s, st2); };
            }
            st.replace(page(new ResultPage(r)));
        };
        stack.push(page(progress.release()));
    };
    pages.push(page(new TextInputPage(spec)));
}

// ---- Cores ---------------------------------------------------------------------------------------------------

namespace {

void showCoreOutcome(RetroAchievementsService *s, PageStack &stack);

void pushInstallProgress(RetroAchievementsService *s, PageStack &pages) {
    ProgressSpec spec;
    spec.header = ui::Text::key("settings.cat.retroachievements");
    spec.title = ui::Text::key("settings.retroachievements.cores.installing.title");
    spec.status = ui::Text::key("settings.retroachievements.cores.installing.status");
    spec.cancellable = true;
    spec.onCancel = [s](PageStack &stack) {
        s->cancelCores();
        stack.toast(ui::Text::key("settings.retroachievements.cores.stopped"));
    };
    spec.onLeave = [s]() { s->cancelCores(); };
    std::unique_ptr<ProgressPage> progress(new ProgressPage(spec));
    progress->onUpdate = [s](ProgressPage &p, PageStack &stack) {
        const RaCoreProgress c = s->cores();
        if (c.phase == RaCoreProgress::Phase::Installing) {
            p.setFraction(c.fraction);
            p.setStatus(ui::Text::data(ui::format("settings.retroachievements.cores.installing.current", {c.current})));
            p.setDetail(ui::Text::data(ui::format("settings.retroachievements.cores.installing.count",
                                                  {std::to_string(c.done + c.failed + 1), std::to_string(c.pending)})));
            return;
        }
        showCoreOutcome(s, stack);
    };
    pages.push(page(progress.release()));
}

void showCoreOutcome(RetroAchievementsService *s, PageStack &stack) {
    const RaCoreProgress c = s->cores();
    ResultSpec r;
    r.title = ui::Text::key("settings.cat.retroachievements");
    switch (c.phase) {
    case RaCoreProgress::Phase::Ready:
        if (c.pending == 0) {
            const RaCoreSummary sum = s->coreSummary();
            r.kind = ResultSpec::Done;
            r.status = ui::Text::key("settings.retroachievements.cores.upToDate.status");
            r.body = ui::Text::data(ui::format("settings.retroachievements.cores.upToDate.body", {std::to_string(sum.installed)}));
            break;
        } else {
            ConfirmSpec confirm;
            confirm.title = ui::Text::key("settings.retroachievements.cores.confirm.title");
            confirm.body = ui::Text::data(ui::format("settings.retroachievements.cores.confirm.body",
                                                     {std::to_string(c.pending), joinNames(c.cores), sizeText(c.pendingBytes)}));
            confirm.confirmHint = ui::Text::key("settings.retroachievements.cores.confirm.install");
            confirm.onConfirm = [s](PageStack &stack2) {
                if (s->startCoreInstall()) pushInstallProgress(s, stack2);
            };
            stack.replace(page(new ConfirmPage(confirm)));
            return;
        }
    case RaCoreProgress::Phase::Done:
        if (c.failed == 0) {
            r.kind = ResultSpec::Done;
            r.status = ui::Text::key("settings.retroachievements.cores.done.status");
            r.body = ui::Text::data(ui::format("settings.retroachievements.cores.done.body", {std::to_string(c.done)}));
        } else {
            r.kind = c.done > 0 ? ResultSpec::Warning : ResultSpec::Error;
            r.status = ui::Text::key("settings.retroachievements.cores.partial.status");
            r.title = ui::Text::key(c.done > 0 ? "settings.cat.retroachievements" : "settings.retroachievements.cores.failed.title");
            r.body = ui::Text::data(ui::format(c.done > 0 ? "settings.retroachievements.cores.partial.body" : "settings.retroachievements.cores.failed.body",
                                               {std::to_string(c.done), std::to_string(c.failed)}));
            r.whatToDo = ui::Text::key("settings.retroachievements.cores.failed.todo");
            r.details = ui::Text::data(c.detail);
            if (r.kind == ResultSpec::Error) r.onRetry = [s](PageStack &stack2) { stack2.pop(); openCores(*s, stack2); };
        }
        break;
    case RaCoreProgress::Phase::Failed:
        r.kind = ResultSpec::Error;
        r.title = ui::Text::key("settings.retroachievements.cores.check.failed.title");
        r.body = ui::Text::data(c.message.empty() ? ui::format("settings.retroachievements.cores.check.failed.body", {}) : c.message);
        r.whatToDo = ui::Text::key("settings.retroachievements.cores.check.failed.todo");
        r.details = ui::Text::data(c.detail);
        r.onRetry = [s](PageStack &stack2) { stack2.pop(); openCores(*s, stack2); };
        break;
    case RaCoreProgress::Phase::Idle:        // cancelled: just close
    case RaCoreProgress::Phase::Checking:
    case RaCoreProgress::Phase::Installing:
        stack.pop();
        return;
    }
    stack.replace(page(new ResultPage(r)));
}

}  // namespace

void openCores(RetroAchievementsService &svc, PageStack &pages) {
    RetroAchievementsService *s = &svc;
    const RaCoreProgress now = s->cores();
    if (now.phase == RaCoreProgress::Phase::Installing) { pushInstallProgress(s, pages); return; }
    if (now.phase != RaCoreProgress::Phase::Checking) s->startCoreCheck();

    ProgressSpec spec;
    spec.header = ui::Text::key("settings.cat.retroachievements");
    spec.title = ui::Text::key("settings.retroachievements.cores.checking.title");
    spec.status = ui::Text::key("settings.retroachievements.cores.checking.status");
    spec.cancellable = true;
    spec.onCancel = [s](PageStack &) { s->cancelCores(); };
    spec.onLeave = [s]() { if (s->cores().phase == RaCoreProgress::Phase::Checking) s->cancelCores(); };
    std::unique_ptr<ProgressPage> progress(new ProgressPage(spec));
    progress->onUpdate = [s](ProgressPage &p, PageStack &stack) {
        const RaCoreProgress c = s->cores();
        if (c.phase == RaCoreProgress::Phase::Checking) {
            p.setFraction(c.fraction);
            if (!c.current.empty()) p.setDetail(ui::Text::data(c.current));
            return;
        }
        showCoreOutcome(s, stack);
    };
    pages.push(page(progress.release()));
}

void registerRaPageStrings(ui::Catalog &c) {
    const char *const E = "\xE2\x80\xA6";   // the ellipsis
    c.set("settings.retroachievements.points", "{1} points ({2} softcore)");

    c.set("settings.retroachievements.user.title", "RetroAchievements user name");
    c.set("settings.retroachievements.user.placeholder", std::string("Enter user name") + E);
    c.set("settings.retroachievements.user.message", "The user name of your RetroAchievements account");
    c.set("settings.retroachievements.user.empty", "Enter your user name.");
    c.set("settings.retroachievements.password.title", "RetroAchievements password");
    c.set("settings.retroachievements.password.placeholder", std::string("Enter password") + E);
    c.set("settings.retroachievements.password.message",
          "The password is saved on this MiSTer's SD card as plain text. Use one that you use nowhere else.");
    c.set("settings.retroachievements.password.empty", "Enter your password.");

    c.set("settings.retroachievements.signin.working.title", "Signing in");
    c.set("settings.retroachievements.signin.working.status", std::string("Contacting RetroAchievements") + E);
    c.set("settings.retroachievements.signin.working.detail", "This takes some time, hang on! Nothing is stuck or broken.");
    c.set("settings.retroachievements.signin.done.status", "Signed in");
    c.set("settings.retroachievements.signin.done.body", "You are signed in as {1}. {2}.");
    c.set("settings.retroachievements.signin.rejected.title", "Sign-in not accepted");
    c.set("settings.retroachievements.signin.rejected.body",
          "RetroAchievements did not accept the user name or the password. Nothing was changed.");
    c.set("settings.retroachievements.signin.rejected.todo", "Check both and try again.");
    c.set("settings.retroachievements.signin.offline.title", "RetroAchievements could not be reached");
    c.set("settings.retroachievements.signin.offline.body", "The sign-in could not be sent. Nothing was changed.");
    c.set("settings.retroachievements.signin.offline.todo", "Check the internet connection and try again.");
    c.set("settings.retroachievements.signin.failed.title", "Could not save the sign-in");
    c.set("settings.retroachievements.signin.failed.body",
          "RetroAchievements accepted the sign-in, but it could not be saved on this MiSTer. Nothing was changed.");
    c.set("settings.retroachievements.signin.failed.todo", "Check that the SD card is not full or write-protected.");

    c.set("settings.retroachievements.apikey.title", "RetroAchievements Web API key");
    c.set("settings.retroachievements.apikey.placeholder", std::string("Enter key") + E);
    c.set("settings.retroachievements.apikey.message", "Not your password: the key from your Control Panel on retroachievements.org. Leave it empty to remove it.");
    c.set("settings.retroachievements.apikey.saved", "Web API key saved");
    c.set("settings.retroachievements.apikey.checking.title", "Checking the key");
    c.set("settings.retroachievements.apikey.checking.status", std::string("Asking RetroAchievements") + E);
    c.set("settings.retroachievements.apikey.ok.status", "Key accepted");
    c.set("settings.retroachievements.apikey.ok.body", "RetroAchievements accepted the Web API key. The Profile tab and the achievements of a game use it now.");
    c.set("settings.retroachievements.apikey.rejected.title", "The key was not accepted");
    c.set("settings.retroachievements.apikey.rejected.body", "RetroAchievements did not accept this Web API key.");
    c.set("settings.retroachievements.apikey.kept", "The key is saved as you typed it.");
    c.set("settings.retroachievements.apikey.rejected.todo", "Open the key again and check every letter and digit; Show reveals what you typed. Capital and small letters count.");
    c.set("settings.retroachievements.apikey.removed", "Web API key removed");
    c.set("settings.retroachievements.apikey.failed.title", "Could not save the key");
    c.set("settings.retroachievements.apikey.failed.body", "Nothing was changed. The key may only have letters and digits, or the file could not be written.");
    c.set("settings.retroachievements.apikey.failed.todo", "Copy the key again from your Control Panel on retroachievements.org.");

    c.set("settings.retroachievements.signout.title", "Sign out");
    c.set("settings.retroachievements.signout.body",
          "Remove the user name and password of {1} from this MiSTer? Your achievements stay on RetroAchievements.");
    c.set("settings.retroachievements.signout.confirm", "Sign out");
    c.set("settings.retroachievements.signout.done", "Signed out");
    c.set("settings.retroachievements.signout.failed.title", "Could not sign out");
    c.set("settings.retroachievements.signout.failed.body", "Nothing was changed. The settings file could not be written.");

    c.set("settings.retroachievements.cores.checking.title", "Checking RetroAchievements cores");
    c.set("settings.retroachievements.cores.checking.status", std::string("Looking for the newest cores") + E);
    c.set("settings.retroachievements.cores.check.failed.title", "Could not check the cores");
    c.set("settings.retroachievements.cores.check.failed.body", "The list of cores could not be loaded. Nothing was changed.");
    c.set("settings.retroachievements.cores.check.failed.todo", "Check the internet connection and try again.");
    c.set("settings.retroachievements.cores.upToDate.status", "Up to date");
    c.set("settings.retroachievements.cores.upToDate.body", "All {1} RetroAchievements cores are installed and up to date.");
    c.set("settings.retroachievements.cores.confirm.title", "Install RetroAchievements cores");
    c.set("settings.retroachievements.cores.confirm.body", "{1} cores will be installed or updated: {2}. Download size: about {3}.");
    c.set("settings.retroachievements.cores.confirm.install", "Install");
    c.set("settings.retroachievements.cores.installing.title", "Installing RetroAchievements cores");
    c.set("settings.retroachievements.cores.installing.status", std::string("Downloading") + E);
    c.set("settings.retroachievements.cores.installing.current", std::string("Downloading {1}") + E);
    c.set("settings.retroachievements.cores.installing.count", "Core {1} of {2}");
    c.set("settings.retroachievements.cores.stopped", "Stopped. Cores that are installed stay.");
    c.set("settings.retroachievements.cores.done.status", "Installed");
    c.set("settings.retroachievements.cores.done.body", "{1} RetroAchievements cores are installed. They are used when RetroAchievements is on.");
    c.set("settings.retroachievements.cores.partial.status", "Partly installed");
    c.set("settings.retroachievements.cores.partial.body", "{1} cores were installed, {2} could not be installed. The others work.");
    c.set("settings.retroachievements.cores.failed.title", "Could not install the cores");
    c.set("settings.retroachievements.cores.failed.body", "No core was installed ({2} failed). Nothing was changed.");
    c.set("settings.retroachievements.cores.failed.todo", "Try again later.");
}

}  // namespace retroachievements
}  // namespace patsgui
