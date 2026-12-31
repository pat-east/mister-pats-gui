#include "bridge/settings/AppControllersSettings.h"

#include <linux/input.h>

#include "ButtonLabels.h"
#include "ControllerId.h"
#include "ControllerMap.h"
#include "Input.h"
#include <map>

#include "MisterIni.h"
#include "Paths.h"
#include "Preferences.h"
#include "SafeFileWrite.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace {

// The keys the wizard and the test read: Classic's candidateButtonCodes() (0x120..0x13e and the four digital D-pad keys),
// which also hold every gamepad button the test shows (BTN_SOUTH .. BTN_MODE).
const unsigned short kDpadKeys[4] = {BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT};
// The gamepad codes the test asks logicalKeyState() for (a pad without gamepad buttons maps its joystick buttons).
const unsigned short kLogicalKeys[] = {BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST, BTN_TL, BTN_TR, BTN_TL2, BTN_TR2, BTN_SELECT, BTN_START};

void arrayOf(const ControllerMap::Slots &from, std::array<uint32_t, 38> &to) {
    for (int i = 0; i < ControllerMap::kSlotCount; ++i) to[size_t(i)] = from.values[i];
}

const char *const kHistoryFile = MISTER_PAT_ROOT "/controller-history.tsv";

std::string oneLine(std::string s) {   // a tab or a line break in a device name would break the file
    for (char &c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

}  // namespace

// The list entry of one device. The `.map` name is MiSTer's own: with controller_unique_mapping it carries the hash of the port.
patsgui::ControllerInfo AppControllersSettings::infoOf(const Input::DeviceInfo &d) const {
    loadUniqueSetting();
    patsgui::ControllerInfo c;
    c.deviceId = d.eventNumber;
    c.name = d.name;
    c.vendor = d.vendor;
    c.product = d.product;
    ControllerId::Pad pad;
    pad.vendor = d.vendor;
    pad.product = d.product;
    pad.name = d.name;
    pad.phys = d.phys;
    pad.uniq = d.uniq;
    c.idstr = ControllerId::idstr(pad, uniqueSetting_);
    c.uniqueMapping = ControllerId::isUnique(d.vendor, d.product, uniqueSetting_);
    c.port = d.phys;
    c.hasHat = d.hasHat;
    return c;
}

void AppControllersSettings::loadUniqueSetting() const {
    if (uniqueLoaded_) return;
    uniqueLoaded_ = true;
    uniqueSetting_.clear();
    std::map<std::string, std::string> values;
    if (MisterIni::readValues(values)) {
        const auto it = values.find("controller_unique_mapping");
        if (it != values.end()) ControllerId::addUniqueEntry(uniqueSetting_, it->second);
    }
}

AppControllersSettings::~AppControllersSettings() {
    env_.context.settingsHost.rawInputWanted = false;   // never leave the pad captured
    bluetooth_.cancel();                                  // and never leave btpair running
}

bool AppControllersSettings::available() const { return input() != nullptr; }

void AppControllersSettings::update(float) { ++frame_; }

// ---- Face-button labels: the two setters Classic's row calls (SettingsScreen.cpp buildRows(), "Face-button labels").
// The new GUI follows through the look bridge (LookBridge.cpp reads Preferences::faceButtonStyle every frame).
std::string AppControllersSettings::faceButtonStyle() const { return env_.context.preferences.faceButtonStyle(); }

void AppControllersSettings::setFaceButtonStyle(const std::string &style) {
    if (style != "xbox" && style != "playstation" && style != "nintendo") return;
    env_.context.preferences.setFaceButtonStyle(style);
    ::setFaceButtonStyle(style);
    if (env_.invalidate) env_.invalidate();
}

// ---- Which face button confirms: the preference, the live input, and the hints (the look bridge reads the preference).
bool AppControllersSettings::confirmOnRight() const { return env_.context.preferences.confirmOnRight(); }

void AppControllersSettings::setConfirmOnRight(bool right) {
    env_.context.preferences.setConfirmOnRight(right);
    if (Input *in = input()) in->setConfirmOnRight(right);
    if (env_.invalidate) env_.invalidate();
}

// ---- The history of controllers: one line each, "idstr TAB vendor TAB product TAB unique TAB port TAB name", newest first.
void AppControllersSettings::loadHistory() {
    if (historyLoaded_) return;
    historyLoaded_ = true;
    history_.clear();
    std::ifstream in(kHistoryFile);
    std::string line;
    while (std::getline(in, line) && int(history_.size()) < patsgui::ControllersService::kHistoryMax * 2) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string part;
        while (std::getline(ss, part, '\t')) f.push_back(part);
        if (f.size() < 6 || f[0].empty()) continue;
        Remembered r;
        r.idstr = f[0];
        r.vendor = int(std::strtol(f[1].c_str(), nullptr, 16));
        r.product = int(std::strtol(f[2].c_str(), nullptr, 16));
        r.uniqueMapping = f[3] == "1";
        r.port = f[4];
        r.name = f[5];
        history_.push_back(r);
    }
}

void AppControllersSettings::saveHistory() const {
    std::string out;
    char ids[24];
    for (const Remembered &r : history_) {
        std::snprintf(ids, sizeof(ids), "%x\t%x", unsigned(r.vendor) & 0xFFFFu, unsigned(r.product) & 0xFFFFu);
        out += r.idstr + "\t" + ids + "\t" + (r.uniqueMapping ? "1" : "0") + "\t" + oneLine(r.port) + "\t" + oneLine(r.name) + "\n";
    }
    SafeFileWrite::atomicWrite(kHistoryFile, out);
}

// The connected controllers are in cache_. A new one goes to the front, one whose name or port changed is updated in place; only then the
// file is written. The oldest controllers that are not connected fall off the end beyond kHistoryMax.
void AppControllersSettings::rememberConnected() {
    loadHistory();
    bool dirty = false;
    for (const patsgui::ControllerInfo &c : cache_) {
        Remembered r;
        r.idstr = c.idstr;
        r.name = oneLine(c.name);
        r.port = oneLine(c.port);
        r.vendor = c.vendor;
        r.product = c.product;
        r.uniqueMapping = c.uniqueMapping;
        size_t at = history_.size();
        for (size_t i = 0; i < history_.size(); ++i)
            if (history_[i].idstr == r.idstr) { at = i; break; }
        if (at == history_.size()) {
            history_.insert(history_.begin(), r);
            dirty = true;
        } else if (history_[at].name != r.name || history_[at].port != r.port || history_[at].vendor != r.vendor ||
                   history_[at].product != r.product || history_[at].uniqueMapping != r.uniqueMapping) {
            history_[at] = r;
            dirty = true;
        }
    }
    auto connected = [&](const Remembered &r) {
        for (const patsgui::ControllerInfo &c : cache_)
            if (c.idstr == r.idstr) return true;
        return false;
    };
    int away = 0;
    for (const Remembered &r : history_)
        if (!connected(r)) ++away;
    for (size_t i = history_.size(); i-- > 0 && away > patsgui::ControllersService::kHistoryMax;) {
        if (connected(history_[i])) continue;
        history_.erase(history_.begin() + long(i));
        --away;
        dirty = true;
    }
    if (dirty) saveHistory();
}

bool AppControllersSettings::clearControllerHistory() {
    loadHistory();
    std::vector<Remembered> keep;
    for (const Remembered &r : history_) {
        bool on = false;
        for (const patsgui::ControllerInfo &c : cache_)
            if (c.connected && c.idstr == r.idstr) on = true;
        if (on) keep.push_back(r);
    }
    history_ = keep;
    saveHistory();
    refreshControllers();
    return true;
}

// ---- The list: ControllersScreen::refresh() / rebuildRows(). Connected controllers first, then the remembered ones.
void AppControllersSettings::refreshControllers() {
    cache_.clear();
    uniqueLoaded_ = false;   // the user may have changed MiSTer.ini since the list was built
    Input *in = input();
    if (in) {
        for (const Input::DeviceInfo &d : in->listDevices()) {
            if (d.name.find("pico_ir_keyboard") != std::string::npos) continue;   // an IR receiver that shows up as a pad: not a controller (owner, 2026-12-21)
            if (!d.hasPadButtons) continue;   // a DualSense's Touchpad and Motion Sensors nodes: a controller is the node with the buttons
            patsgui::ControllerInfo c = infoOf(d);
            int32_t lo = 0, hi = 0;
            c.hasAnalogStick = in->absInfo(in->findSlot(d.eventNumber), ABS_X, lo, hi);
            cache_.push_back(c);
        }
        rememberConnected();   // before the others are appended: it merges exactly the connected devices
    }
    const size_t connectedCount = cache_.size();
    for (const Remembered &r : history_) {
        bool on = false;
        for (size_t i = 0; i < connectedCount; ++i)
            if (cache_[i].idstr == r.idstr) on = true;
        if (on) continue;
        patsgui::ControllerInfo c;
        c.connected = false;
        c.name = r.name;
        c.vendor = r.vendor;
        c.product = r.product;
        c.idstr = r.idstr;
        c.uniqueMapping = r.uniqueMapping;
        c.port = r.port;
        cache_.push_back(c);
    }
    for (size_t i = 0; i < cache_.size(); ++i) {
        if (i < connectedCount)
            for (size_t j = 0; j < connectedCount; ++j)
                if (i != j && cache_[i].idstr == cache_[j].idstr) cache_[i].sharesMapping = true;
        const uint32_t vidPid = ControllerId::vidPid(uint16_t(cache_[i].vendor), uint16_t(cache_[i].product));
        int value = 0;
        cache_[i].hasDeadzone = MisterIni::readDeadzone(vidPid, value);   // read once per refresh, never per frame (SD card)
        cache_[i].deadzone = value;
        ControllerMap::Slots mapped;
        cache_[i].hasMapping = ControllerMap::read(cache_[i].idstr, mapped);
    }
}

bool AppControllersSettings::bluetoothAvailable() const { return Bluetooth::adapterPresent(); }

std::vector<patsgui::ControllerInfo> AppControllersSettings::listDevices() {
    std::vector<patsgui::ControllerInfo> out;
    if (Input *in = input())
        for (const Input::DeviceInfo &d : in->listDevices())
            if (d.hasPadButtons) out.push_back(infoOf(d));   // the new-pad search compares these lists: the gamepad node, never Touchpad or Motion Sensors
    return out;
}

bool AppControllersSettings::find(int deviceId, patsgui::ControllerInfo &out, int *slot) const {
    Input *in = input();
    if (!in) return false;
    for (const Input::DeviceInfo &d : in->listDevices()) {
        if (d.eventNumber != deviceId) continue;
        out = infoOf(d);
        if (slot) *slot = d.slot;
        return true;
    }
    return false;
}

// ---- Raw state: the same reads as Classic (anyInputActive, renderInputTest, captureWizardStep), once per frame.
patsgui::PadSnapshot AppControllersSettings::readPad(int slot) const {
    patsgui::PadSnapshot s;
    Input *in = input();
    if (!in || slot < 0) return s;
    s.connected = true;
    for (unsigned short k = BTN_TRIGGER; k <= BTN_THUMBR; ++k) {
        if (in->keyState(slot, k)) s.keys.set(k);
        if (in->keyReported(slot, k)) s.reported.set(k);
    }
    for (unsigned short k : kDpadKeys) {
        if (in->keyState(slot, k)) s.keys.set(k);
        if (in->keyReported(slot, k)) s.reported.set(k);
    }
    for (unsigned short k : kLogicalKeys)
        if (in->logicalKeyState(slot, k)) s.logicalKeys.set(k);
    for (int i = 0; i < 6; ++i) {
        int32_t lo = 0, hi = 0;
        if (!in->absInfo(slot, uint16_t(i), lo, hi)) continue;
        s.axes[i].present = true;
        s.axes[i].minimum = lo;
        s.axes[i].maximum = hi;
        s.axes[i].value = in->absValue(slot, uint16_t(i));
    }
    for (int i = 0; i < 8; ++i) {
        int32_t lo = 0, hi = 0;
        const uint16_t code = uint16_t(ABS_HAT0X + i);
        if (!in->absInfo(slot, code, lo, hi)) continue;
        s.hats[i].present = true;
        s.hats[i].minimum = lo;
        s.hats[i].maximum = hi;
        s.hats[i].value = in->absValue(slot, code);
    }
    s.genericPad = in->isGenericPad(slot);
    s.axisDirX = in->axisDirection(slot, ABS_X);
    s.axisDirY = in->axisDirection(slot, ABS_Y);
    return s;
}

patsgui::PadSnapshot AppControllersSettings::pad(int deviceId) {
    if (cachedFrame_ == frame_ && cachedDevice_ == deviceId) return cachedPad_;   // one pass per frame and device
    Input *in = input();
    patsgui::PadSnapshot s;
    if (in) s = readPad(in->findSlot(deviceId));
    cachedFrame_ = frame_;
    cachedDevice_ = deviceId;
    cachedPad_ = s;
    return s;
}

// Classic: ControllersScreen::wantsRawInput(); App skips Action dispatch while it is set.
void AppControllersSettings::setRawInputWanted(bool wanted) { env_.context.settingsHost.rawInputWanted = wanted; }

// ---- MiSTer.ini deadzone line.
bool AppControllersSettings::readDeadzone(int deviceId, int &value) {
    patsgui::ControllerInfo d;
    if (!find(deviceId, d)) return false;
    return MisterIni::readDeadzone(ControllerId::vidPid(uint16_t(d.vendor), uint16_t(d.product)), value);
}

bool AppControllersSettings::saveDeadzone(int deviceId, int value) {
    patsgui::ControllerInfo d;
    if (!find(deviceId, d)) return false;
    if (!MisterIni::writeDeadzone(ControllerId::vidPid(uint16_t(d.vendor), uint16_t(d.product)), value)) return false;
    for (patsgui::ControllerInfo &c : cache_)   // Classic updates the focused row only, not an identical pad's
        if (c.deviceId == deviceId) { c.hasDeadzone = true; c.deadzone = value; }
    return true;
}

// ---- The .map file.
bool AppControllersSettings::readMapping(int deviceId, std::array<uint32_t, 38> &slots) {
    slots.fill(0);
    patsgui::ControllerInfo d;
    if (!find(deviceId, d)) return false;
    ControllerMap::Slots m;
    const bool ok = ControllerMap::read(d.idstr, m);   // v4, or v3 when only that exists
    arrayOf(m, slots);
    return ok;
}

bool AppControllersSettings::writeMapping(int deviceId, const std::array<uint32_t, 38> &slots) {
    patsgui::ControllerInfo d;
    if (!find(deviceId, d)) return false;
    // The wizard hands back all 38 slots (it started from the existing ones). What the file holds besides them, the trailer
    // (right-stick directions, the Misc button), stays as it is: it came from the MiSTer's own mapping.
    ControllerMap::Slots m;
    ControllerMap::read(d.idstr, m);
    for (int i = 0; i < ControllerMap::kSlotCount; ++i) m.values[i] = slots[size_t(i)];
    if (!ControllerMap::write(d.idstr, m)) return false;
    for (patsgui::ControllerInfo &c : cache_)
        if (c.deviceId == deviceId) c.hasMapping = true;
    return true;
}

// ---- controller_unique_mapping.
bool AppControllersSettings::uniqueMappingOn() {
    loadUniqueSetting();
    for (uint32_t entry : uniqueSetting_) {
        if (!entry) break;
        return true;
    }
    return false;
}

bool AppControllersSettings::setUniqueMapping(bool on) {
    std::string error;
    IniEdit::Change change;
    change.key = "controller_unique_mapping";
    if (on) change.value = "1";
    else change.unset = true;   // back to the MiSTer's own default (off)
    const std::vector<IniEdit::Change> changes = {change};
    if (!MisterIni::writeChanges(changes, error)) return false;
    uniqueLoaded_ = false;
    loadHistory();          // the remembered controllers' mapping names are from the other setting: forget them
    history_.clear();
    saveHistory();
    refreshControllers();   // every .map name changed with it
    return true;
}

// ---- Bluetooth (btpair).
bool AppControllersSettings::startBluetoothScan() { return bluetooth_.startScanning(); }
bool AppControllersSettings::nextBluetoothLine(std::string &line) { return bluetooth_.nextLine(line); }
void AppControllersSettings::cancelBluetoothScan() { bluetooth_.cancel(); }
