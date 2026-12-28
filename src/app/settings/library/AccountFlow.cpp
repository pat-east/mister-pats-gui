// ScreenScraper user name and password (Classic: SettingsScreen::openAccountEntry / handleAccountEntry,
// src/legacy/SettingsScreen.cpp:753-830). The on-screen keyboard is the framework's text entry dialog; the password is masked
// (with the Show/Hide key) and the page wipes what was typed when it closes.

#include "app/settings/library/LibraryPages.h"
#include "app/settings/StandardPages.h"

namespace patsgui {
namespace library {

void openAccountEntry(LibraryService &svc, PageStack &pages, bool user) {
    LibraryService *s = &svc;
    TextInputSpec spec;
    spec.entry.title = ui::Text::key(user ? "settings.library.account.user.title" : "settings.library.account.password.title");
    spec.entry.placeholder = ui::Text::key(user ? "settings.library.account.user.placeholder" : "settings.library.account.password.placeholder");
    spec.entry.value = user ? s->screenScraperUser() : std::string();   // the user name starts with the stored one
    spec.entry.masked = !user;
    spec.entry.maxLength = 64;      // OnScreenKeyboard accountKeyboard_{64}
    spec.entry.trim = false;        // no trimming: an empty value is saved as it is and clears the entry
    spec.entry.live = false;
    spec.message = ui::Text::key(user ? "settings.library.account.user.message" : "settings.library.account.password.message");
    spec.onSubmit = [s, user](const std::string &value, PageStack &stack) {
        if (!s->saveScreenScraperLogin(user, value)) {
            ResultSpec failed;   // Classic: context_.showError("Could not save the login", "Nothing was changed. ...")
            failed.kind = ResultSpec::Error;
            failed.title = ui::Text::key("settings.library.account.saveFailed.title");
            failed.body = ui::Text::key("settings.library.account.saveFailed.body");
            stack.push(std::unique_ptr<SettingsPage>(new ResultPage(failed)));
            return;
        }
        stack.toast(ui::Text::key(user ? "settings.library.account.user.saved" : "settings.library.account.password.saved"));
    };
    pages.push(std::unique_ptr<SettingsPage>(new TextInputPage(spec)));
}

// The TheGamesDB API key (Settings -> Game data -> TheGamesDB). A long key is typed on a physical keyboard or pasted letter by letter on the
// pad; it is masked (with the Show/Hide key) because it is a secret of the user's account, and the page wipes it when it closes. The field
// starts empty: the stored key is never shown. Empty and Done removes the key. A new key is tested at once.
void openTheGamesDbKeyEntry(LibraryService &svc, PageStack &pages) {
    LibraryService *s = &svc;
    TextInputSpec spec;
    spec.entry.title = ui::Text::key("settings.library.tgdb.key.title");
    spec.entry.placeholder = ui::Text::key("settings.library.tgdb.key.placeholder");
    spec.entry.masked = true;
    spec.entry.maxLength = 128;     // a TheGamesDB key is 64 characters; the file reader accepts up to 256
    spec.entry.trim = true;
    spec.entry.live = false;
    spec.message = ui::Text::key("settings.library.tgdb.key.message");
    spec.validate = [](const std::string &value) {
        for (char c : value)
            if (c <= ' ' || c >= 127 || c == '"' || c == '\\') return ui::Text::key("settings.library.tgdb.key.invalid");
        return ui::Text();
    };
    spec.invalidTitle = ui::Text::key("settings.library.tgdb.key.invalidTitle");
    spec.onSubmit = [s](const std::string &value, PageStack &stack) {
        if (!s->saveTheGamesDbKey(value)) {
            ResultSpec failed;
            failed.kind = ResultSpec::Error;
            failed.title = ui::Text::key("settings.library.tgdb.key.saveFailed.title");
            failed.body = ui::Text::key("settings.library.tgdb.key.saveFailed.body");
            stack.push(std::unique_ptr<SettingsPage>(new ResultPage(failed)));
            return;
        }
        if (value.empty()) { stack.toast(ui::Text::key("settings.library.tgdb.key.removed")); return; }
        // A new key: test it now, so the user learns at once whether it works (the "key works" notice comes from the row's update).
        if (s->startTheGamesDbCheck()) stack.toast(ui::Text::key("settings.library.tgdb.key.savedChecking"), 4.0f);
        else stack.toast(ui::Text::key("settings.library.tgdb.key.saved"));
    };
    pages.push(std::unique_ptr<SettingsPage>(new TextInputPage(spec)));
}

// The RomM server (Settings -> Game data -> RomM): its address, a Client API Token, or a user name and password. The secrets are masked
// (with the Show/Hide key) and start empty: a stored one is never shown. The address and the user name start with what is stored. Empty
// and Done removes the value. Once the server and a login are there, every save tests the connection at once.
void openRommEntry(LibraryService &svc, PageStack &pages, const std::string &field) {
    LibraryService *s = &svc;
    const std::string k = "settings.library.romm." + field + ".";
    const RommStatus now = s->romm();
    const bool secret = field == "token" || field == "password";
    TextInputSpec spec;
    spec.entry.title = ui::Text::key((k + "title").c_str());
    spec.entry.placeholder = ui::Text::key((k + "placeholder").c_str());
    spec.entry.value = field == "url" ? now.server : field == "user" ? now.user : std::string();
    spec.entry.masked = secret;
    spec.entry.maxLength = field == "url" ? 200 : field == "token" ? 160 : 64;
    spec.entry.trim = field != "password";   // a password is taken as typed
    spec.entry.live = false;
    spec.message = ui::Text::key((k + "message").c_str());
    if (field == "token") {
        spec.validate = [](const std::string &value) {
            for (char c : value)
                if (c <= ' ' || c >= 127) return ui::Text::key("settings.library.romm.token.invalid");
            return ui::Text();
        };
        spec.invalidTitle = ui::Text::key("settings.library.romm.token.invalidTitle");
    }
    spec.onSubmit = [s, field, k](const std::string &value, PageStack &stack) {
        std::string error;
        if (!s->saveRommSetting(field, value, error)) {
            ResultSpec failed;
            failed.kind = ResultSpec::Error;
            failed.title = ui::Text::key(field == "url" ? "settings.library.romm.url.badTitle" : "settings.library.romm.saveFailed.title");
            failed.body = error.empty() ? ui::Text::key("settings.library.romm.saveFailed.body") : ui::Text::data(error);
            stack.push(std::unique_ptr<SettingsPage>(new ResultPage(failed)));
            return;
        }
        if (value.empty()) { stack.toast(ui::Text::key((k + "removed").c_str())); return; }
        // The server and a login are there: test them now, so the user learns at once whether they work (the answer comes from the row's update).
        if (s->romm().configured && s->startRommCheck()) stack.toast(ui::Text::key("settings.library.romm.savedChecking"), 4.0f);
        else stack.toast(ui::Text::key((k + "saved").c_str()));
    };
    pages.push(std::unique_ptr<SettingsPage>(new TextInputPage(spec)));
}

void registerAccountStrings(ui::Catalog &c) {
    c.set("settings.library.romm.url.title", "RomM server");
    c.set("settings.library.romm.url.placeholder", "http://192.168.1.20:8080");
    c.set("settings.library.romm.url.message", "The address you open RomM at in a browser. Leave it empty and press Done to remove it");
    c.set("settings.library.romm.url.saved", "RomM server saved");
    c.set("settings.library.romm.url.removed", "RomM server removed");
    c.set("settings.library.romm.url.badTitle", "Check the address");
    c.set("settings.library.romm.token.title", "RomM API token");
    c.set("settings.library.romm.token.placeholder", "rmm_\xE2\x80\xA6");
    c.set("settings.library.romm.token.message", "Administration, Client API Tokens on your RomM server. Leave it empty and press Done to remove it");
    c.set("settings.library.romm.token.invalidTitle", "Check your token");
    c.set("settings.library.romm.token.invalid", "A token has no spaces. Check what you typed.");
    c.set("settings.library.romm.token.saved", "RomM API token saved");
    c.set("settings.library.romm.token.removed", "RomM API token removed");
    c.set("settings.library.romm.user.title", "RomM user name");
    c.set("settings.library.romm.user.placeholder", "Enter user name\xE2\x80\xA6");
    c.set("settings.library.romm.user.message", "The user name of your RomM account (used when no API token is set)");
    c.set("settings.library.romm.user.saved", "RomM user name saved");
    c.set("settings.library.romm.user.removed", "RomM user name removed");
    c.set("settings.library.romm.password.title", "RomM password");
    c.set("settings.library.romm.password.placeholder", "Enter password\xE2\x80\xA6");
    c.set("settings.library.romm.password.message", "The password of your RomM account");
    c.set("settings.library.romm.password.saved", "RomM password saved");
    c.set("settings.library.romm.password.removed", "RomM password removed");
    c.set("settings.library.romm.savedChecking", "Saved. Checking your RomM server\xE2\x80\xA6");
    c.set("settings.library.romm.saveFailed.title", "Could not save");
    c.set("settings.library.romm.saveFailed.body", "Nothing was changed. The RomM settings file could not be written.");
    c.set("settings.library.tgdb.key.title", "TheGamesDB API key");
    c.set("settings.library.tgdb.key.placeholder", "Enter API key\xE2\x80\xA6");
    c.set("settings.library.tgdb.key.message", "Your key from thegamesdb.net. Leave it empty and press Done to remove the key");
    c.set("settings.library.tgdb.key.invalidTitle", "Check your key");
    c.set("settings.library.tgdb.key.invalid", "A key has no spaces, quotes or backslashes. Check what you typed.");
    c.set("settings.library.tgdb.key.saved", "TheGamesDB API key saved");
    c.set("settings.library.tgdb.key.savedChecking", "API key saved. Checking it\xE2\x80\xA6");
    c.set("settings.library.tgdb.key.removed", "TheGamesDB API key removed");
    c.set("settings.library.tgdb.key.saveFailed.title", "Could not save the key");
    c.set("settings.library.tgdb.key.saveFailed.body", "Nothing was changed. The TheGamesDB settings file could not be written.");
    c.set("settings.library.account.user.title", "ScreenScraper user name");
    c.set("settings.library.account.user.placeholder", "Enter user name\xE2\x80\xA6");
    c.set("settings.library.account.user.message", "The user name of your ScreenScraper account");
    c.set("settings.library.account.user.saved", "ScreenScraper user name saved");
    c.set("settings.library.account.password.title", "ScreenScraper password");
    c.set("settings.library.account.password.placeholder", "Enter password\xE2\x80\xA6");
    c.set("settings.library.account.password.message", "The password of your ScreenScraper account");
    c.set("settings.library.account.password.saved", "ScreenScraper password saved");
    c.set("settings.library.account.saveFailed.title", "Could not save the login");
    c.set("settings.library.account.saveFailed.body", "Nothing was changed. The ScreenScraper settings file could not be written.");
}

}  // namespace library
}  // namespace patsgui
