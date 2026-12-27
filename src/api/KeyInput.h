#pragma once

// Key presses for the MiSTer (docs/API.md, "Controller"): the service types them on a virtual keyboard, so they reach whatever listens for a
// keyboard: the menu GUI, the MiSTer menu and the core that runs. Behind an interface so the tests press nothing. The real one is DeviceKeys
// (DeviceKeys.cpp, a uinput device that exists only while keys are sent).

#include <functional>
#include <string>
#include <memory>
#include <string>
#include <vector>

namespace api {

// One press: the keys go down together (a modifier first), stay down for holdMs and come up again; gapMs of pause follows.
struct KeyStroke {
    std::vector<int> codes;   // Linux key codes
    int holdMs = 80;
    int gapMs = 120;
};

// A controller the MiSTer sees (not the virtual keyboard).
struct PadInfo {
    std::string id;       // opaque, from the list
    std::string name;
    int vendor = 0, product = 0;
    std::vector<std::string> buttons;   // the button names it can press (padButtons() names that it reports, and directions)
    std::string node;                   // its event device; never leaves the service
};

// A direction in a KeyStroke of a pad: the device turns it into the hat, the D-pad keys or the stick, whichever the pad has.
constexpr int kPadUp = -1, kPadDown = -2, kPadLeft = -3, kPadRight = -4;

class KeyInput {
public:
    virtual ~KeyInput() = default;
    // False when keys cannot be sent on this device (no uinput).
    virtual bool available() = 0;
    // The controllers that are connected now.
    virtual std::vector<PadInfo> pads() { return {}; }
    // Sends the strokes one after the other; returns when the last one is up. False with the reason in `error`.
    virtual bool send(const std::vector<KeyStroke> &strokes, std::string &error) = 0;
    // The same on a virtual copy of that controller (same name and ids, so the MiSTer's mapping for it applies); codes are button codes or kPad directions.
    virtual bool sendPad(const PadInfo &pad, const std::vector<KeyStroke> &strokes, std::string &error) { (void)pad; (void)strokes; error = "not supported"; return false; }
};

// The names a client may use ("space", "enter", "f12", "a", "ctrl", plus the aliases "ok", "back", "menu", "skip") and the code of one.
// A name is lower case; a stroke is names joined by "+" ("ctrl+alt+f12").
bool keyCodeOf(const std::string &name, int &code);
std::vector<std::string> keyNames();
struct KeyAlias {
    const char *name;
    const char *key;
    const char *meaning;
};
const std::vector<KeyAlias> &keyAliases();

// The button names of a gamepad ("a", "start", "l1", "up", or a raw code "0x132") and the code of one (a kPad direction for the four directions).
bool padButtonCodeOf(const std::string &name, int &code);
struct PadButton {
    const char *name;
    int code;
};
const std::vector<PadButton> &padButtons();

std::shared_ptr<KeyInput> makeKeyInput();
std::function<std::string()> makeBackupLists();

}  // namespace api
