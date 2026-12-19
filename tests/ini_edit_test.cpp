// Host-side checks for IniEdit, the text layer that edits the [MiSTer] section of MiSTer.ini.
// Whatever is not ours has to survive byte for byte; the keys that start this GUI can never be changed.
//
// Build and run:  make -f tests/Makefile run-ini-edit

#include <cstdio>
#include <string>

#include "../src/device/IniEdit.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-66s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

IniEdit::Change set(const char *key, const char *value) { IniEdit::Change c; c.key = key; c.value = value; return c; }
IniEdit::Change unset(const char *key) { IniEdit::Change c; c.key = key; c.unset = true; return c; }

std::string run(const std::string &in, const std::vector<IniEdit::Change> &changes, bool *ok = nullptr, std::string *err = nullptr) {
    std::string out, error;
    const bool good = IniEdit::apply(in, changes, out, error);
    if (ok) *ok = good;
    if (err) *err = error;
    return good ? out : in;
}

// The shape of the owner's real file.
const char *kReal =
    "[MiSTer]\n"
    "main=mister-pat/MiSTer_gui\n"
    "gui=mister-pat/mister-gui\n"
    "deadzone=0x00790006, 24\n"
    "#rb_terminal=2\n"
    "\n"
    "vga_mode=rgb\n"
    "composite_sync=1\n"
    "#vga_scaler=1\n"
    "\n"
    "[A0CD-*]\n"
    "main=MiSTer_Physical-CD\n"
    "\n"
    "[Saturn]\n"
    "vsync_adjust=0\n";

}  // namespace

int main() {
    // ---- reading
    {
        auto v = IniEdit::read(kReal);
        check(v.size() == 5, "read: five active keys in [MiSTer]");
        check(v["vga_mode"] == "rgb" && v["deadzone"] == "0x00790006, 24", "read: values, a value with a comma and a blank");
        check(v.count("vga_scaler") == 0 && v.count("rb_terminal") == 0, "read: commented lines are not active");
        check(v.count("vsync_adjust") == 0, "read: other sections are not looked at");
        check(IniEdit::read(kReal, "Saturn")["vsync_adjust"] == "0", "read: another section on request");
        check(IniEdit::read("a=1\n[MiSTer]\nx=2\nx=3\n")["x"] == "3", "read: the last active line wins");
        check(IniEdit::read("[mister]\nx=2\n")["x"] == "2", "read: the section name is not case sensitive");
    }

    // ---- replacing a value in place
    {
        std::string out = run(kReal, {set("vga_mode", "cvbs")});
        std::string want = kReal;
        want.replace(want.find("vga_mode=rgb"), 12, "vga_mode=cvbs");
        check(out == want, "set: replaces the value, every other byte unchanged");
    }
    {
        std::string in = "[MiSTer]\nvscale_mode=0       ; fit the screen\n";
        check(run(in, {set("vscale_mode", "1")}) == "[MiSTer]\nvscale_mode=1       ; fit the screen\n", "set: keeps the blanks and the inline comment");
        check(run("[MiSTer]\nkey = old ; c\n", {set("key", "new")}) == "[MiSTer]\nkey = new ; c\n", "set: keeps the spacing around =");
        check(run("[MiSTer]\r\nvscale_mode=0\r\nhdr=0\r\n", {set("hdr", "1")}) == "[MiSTer]\r\nvscale_mode=0\r\nhdr=1\r\n", "set: CRLF line endings stay");
        check(run("[MiSTer]\nhdr=0", {set("hdr", "1")}) == "[MiSTer]\nhdr=1", "set: a missing final newline stays missing");
    }
    {
        std::string out = run("[MiSTer]\nx=1\nx=2\n", {set("x", "9")});
        check(out == "[MiSTer]\nx=1\nx=9\n", "set: of repeated lines the winning (last) one changes");
    }
    {
        std::string out = run(kReal, {set("vsync_adjust", "2")});
        check(out.find("[Saturn]\nvsync_adjust=0\n") != std::string::npos, "set: [Saturn] vsync_adjust stays as it is");
        check(out.find("\nvsync_adjust=2\n") != std::string::npos && out.find("vsync_adjust=2") < out.find("[A0CD-*]"),
              "set: a key that is only in another section is added to [MiSTer]");
    }

    // ---- switching on a commented-out line, adding a new one
    {
        std::string out = run(kReal, {set("vga_scaler", "1")});
        check(out.find("\nvga_scaler=1\n") != std::string::npos && out.find("#vga_scaler") == std::string::npos,
              "set: a commented-out line is switched on where it stands");
        check(out.find("composite_sync=1\nvga_scaler=1\n") != std::string::npos, "set: ... and stays at its place");
    }
    {
        std::string out = run(kReal, {set("video_mode", "8")});
        check(out.find("#vga_scaler=1\nvideo_mode=8\n\n[A0CD-*]") != std::string::npos,
              "set: a new key goes after the last line of the section, before its blank line");
    }
    {
        check(run("[MiSTer]\n", {set("hdr", "1")}) == "[MiSTer]\nhdr=1\n", "set: a section with only a header");
        check(run("[MiSTer]\r\n", {set("hdr", "1")}) == "[MiSTer]\r\nhdr=1\r\n", "set: ... in a CRLF file");
        check(run("[MiSTer]\nx=1", {set("hdr", "1")}) == "[MiSTer]\nx=1\nhdr=1", "set: a new key at the end of a file without a final newline");
    }
    {
        // Prose in comments must not be taken for a setting.
        std::string in = "[MiSTer]\n; vscale_mode=0 fits, 1 is integer\n;; set video_mode=8 to ...\nhdr=0\n";
        std::string out = run(in, {set("video_mode", "8")});
        check(out == "[MiSTer]\n; vscale_mode=0 fits, 1 is integer\n;; set video_mode=8 to ...\nhdr=0\nvideo_mode=8\n",
              "set: example prose in a comment is not a line of the key");
    }

    // ---- unsetting
    {
        std::string out = run(kReal, {unset("composite_sync")});
        std::string want = kReal;
        want.replace(want.find("composite_sync=1"), 16, ";composite_sync=1");
        check(out == want, "unset: comments the line out with ; and keeps the value");
        check(run(kReal, {unset("hdr")}) == kReal, "unset: a key that is not there changes nothing");
        std::string twice = run(kReal, {unset("composite_sync"), set("composite_sync", "0")});
        check(twice.find("\ncomposite_sync=0\n") != std::string::npos && twice.find(";composite_sync") == std::string::npos,
              "unset then set: the same line comes back");
        check(run("[MiSTer]\n  x=1 ; c\n", {unset("x")}) == "[MiSTer]\n  ;x=1 ; c\n", "unset: indentation and inline comment stay");
        check(run("[MiSTer]\nx=1\nx=2\n", {unset("x")}) == "[MiSTer]\n;x=1\n;x=2\n", "unset: every active line of the key");
    }

    // ---- several changes, order
    {
        std::string out = run("[MiSTer]\nhdr=0\n", {set("video_mode", "8"), set("vscale_mode", "1"), set("hdr", "1")});
        check(out == "[MiSTer]\nhdr=1\nvideo_mode=8\nvscale_mode=1\n", "several: applied in order, new lines keep that order");
    }

    // ---- refusals leave everything alone
    {
        bool ok = true; std::string err;
        std::string out = run(kReal, {set("hdr", "1"), set("main", "x")}, &ok, &err);
        check(!ok && out == kReal && !err.empty(), "refuse: main (nothing is applied, not even the valid change before it)");
        run(kReal, {set("gui", "x")}, &ok); check(!ok, "refuse: gui");
        run(kReal, {unset("main")}, &ok); check(!ok, "refuse: unsetting main");
        run(kReal, {set("Hdr", "1")}, &ok); check(!ok, "refuse: an invalid key (capital)");
        run(kReal, {set("", "1")}, &ok); check(!ok, "refuse: an empty key");
        run(kReal, {set("a b", "1")}, &ok); check(!ok, "refuse: a key with a blank");
        run(kReal, {set("hdr", "1\nmain=x")}, &ok); check(!ok, "refuse: a value with a line break (no second line smuggled in)");
        run(kReal, {set("hdr", "1 ; x")}, &ok); check(!ok, "refuse: a value with a comment mark");
        run(kReal, {set("hdr", "")}, &ok); check(!ok, "refuse: an empty value");
        run(kReal, {set("hdr", " 1")}, &ok); check(!ok, "refuse: a value with a leading blank");
        run("x=1\n[Saturn]\ny=2\n", {set("hdr", "1")}, &ok, &err); check(!ok && err.find("[MiSTer]") != std::string::npos, "refuse: a file without a [MiSTer] section");
        check(IniEdit::isProtectedKey("main") && IniEdit::isProtectedKey("gui") && !IniEdit::isProtectedKey("hdr"), "protected: exactly main and gui");
    }

    // ---- a core's section: written into its own section, created when missing, the others untouched
    {
        IniEdit::Change c = set("video_mode", "6"); c.section = "SNES";
        bool ok = false; std::string err;
        std::string out = run(kReal, {c}, &ok, &err);
        check(ok, "core section: a change for a section the file does not have is accepted");
        check(IniEdit::read(out, "SNES")["video_mode"] == "6", "core section: the section is added with the value");
        check(IniEdit::read(out)["video_mode"] == IniEdit::read(kReal)["video_mode"], "core section: [MiSTer] keeps its own value");
        check(out.compare(0, std::string(kReal).size(), kReal) == 0, "core section: everything before the new section is byte for byte the same");
        std::string again = run(out, {[&] { IniEdit::Change d = set("video_mode", "8"); d.section = "SNES"; return d; }()}, &ok);
        check(IniEdit::read(again, "SNES")["video_mode"] == "8", "core section: a second change replaces the line in the core's section");
        IniEdit::Change u = unset("video_mode"); u.section = "SNES";
        std::string gone = run(again, {u}, &ok);
        check(IniEdit::read(gone, "SNES").count("video_mode") == 0 && IniEdit::read(gone).count("video_mode") == IniEdit::read(kReal).count("video_mode"),
              "core section: back to global comments the line out in the core only");
        IniEdit::Change u2 = unset("hdr"); u2.section = "NES";
        check(run(kReal, {u2}, &ok) == kReal && ok, "core section: unsetting in a section the file does not have changes nothing");
        IniEdit::Change bad = set("hdr", "1"); bad.section = "A]B";
        run(kReal, {bad}, &ok); check(!ok, "core section: an invalid section name is refused");
        IniEdit::Change prot = set("main", "x"); prot.section = "SNES";
        run(kReal, {prot}, &ok); check(!ok, "core section: main stays protected in every section");
        const std::vector<std::string> names = IniEdit::sections(out);
        check(names.size() >= 2 && names.front() == "MiSTer" && names.back() == "SNES", "sections(): the names in file order");
    }

    // ---- the protected lines survive any valid change untouched
    {
        std::string out = run(kReal, {set("video_mode", "8"), set("vscale_mode", "1"), unset("composite_sync"), set("hdr", "1"), set("vga_mode", "cvbs")});
        auto v = IniEdit::read(out);
        check(v["main"] == "mister-pat/MiSTer_gui" && v["gui"] == "mister-pat/mister-gui", "protected lines: unchanged after a mixed edit");
        check(out.find("[A0CD-*]\nmain=MiSTer_Physical-CD\n") != std::string::npos, "other sections: unchanged after a mixed edit");
    }

    std::printf("\n%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
