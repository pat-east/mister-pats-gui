#pragma once

// What the Controllers category needs from the host. Classic: Preferences face-button style + ButtonLabels, Input
// (devices and raw state), ControllerMap (.map files), MisterIni (the deadzone line), Bluetooth (btpair); the screen
// src/legacy/ControllersScreen.*. Owned by the Controllers agent.
//
// The split: the host does the I/O (devices, files, the btpair process), the category (src/app/settings/controllers/)
// keeps every state machine of Classic's ControllersScreen (list, input test, deadzone, the mapping wizard with its
// capture rules and timers, Bluetooth pairing), so they run unchanged against fake services on the host.
// Plain value types only; raw evdev numbers are integers (src/app/ includes no <linux/input.h>).

#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <vector>

namespace patsgui {

// One open input device (Classic: Input::DeviceInfo + the file facts ControllersScreen::rebuildRows() reads once).
struct ControllerInfo {
    int deviceId = -1;              // the evdev event number: stable while the device is connected (never a slot)
    std::string name;
    int vendor = 0, product = 0;    // shown as "%04x:%04x"
    std::string idstr;              // ControllerId::idstr: "045e_02a1", or "045e_02a1_1a2b3c4d" with unique mapping (the .map file name part)
    bool uniqueMapping = false;     // controller_unique_mapping applies to this pad: its mapping belongs to this port (or MAC)
    std::string port;               // where it is connected: the kernel's Phys, e.g. "usb-ffb40000.usb-1.6/input0" (may be empty)
    bool hasHat = false;            // the device reports ABS_HAT0X
    bool hasAnalogStick = false;    // ABS_X has a range: the deadzone can be adjusted
    bool sharesMapping = false;     // another listed device has the same idstr
    bool hasDeadzone = false;       // a `deadzone=` line for this vendor:product exists in MiSTer.ini
    int deadzone = 0;
    bool hasMapping = false;        // a valid .map file exists
    // false: a controller the GUI saw before that is not connected now (the history, listed after the connected ones). Its
    // deviceId is -1; test, deadzone and button mapping are not available for it, the file facts above are read as for any other.
    bool connected = true;
};

// One absolute axis: present when the device reports it with a range (Input::absInfo).
struct AxisReading {
    bool present = false;
    int value = 0, minimum = 0, maximum = 0;
};

// The raw state of one device, read in one pass per frame, no file access (Classic reads it through
// Input::keyState / logicalKeyState / absInfo / absValue / axisDirection / isGenericPad).
struct PadSnapshot {
    static constexpr int kKeyCount = 768;           // KEY_MAX + 1
    bool connected = false;                         // false: the device is gone
    std::bitset<kKeyCount> keys;                    // raw evdev keys held, indexed by code
    std::bitset<kKeyCount> reported;                // the gamepad/joystick keys the device says it has (same range as `keys`)
    std::bitset<kKeyCount> logicalKeys;             // gamepad codes; a generic pad's joystick buttons mapped (logicalKeyState)
    AxisReading axes[6];                            // ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ
    AxisReading hats[8];                            // ABS_HAT0X .. ABS_HAT3Y
    bool genericPad = false;                        // a pad with no gamepad buttons (Input::isGenericPad)
    int axisDirX = 0, axisDirY = 0;                 // Input::axisDirection(ABS_X / ABS_Y): -1, 0, 1 (generic pads)
};

class ControllersService {
public:
    virtual ~ControllersService() = default;
    virtual bool available() const = 0;             // the host has an Input (SettingsHost::input)
    virtual void update(float deltaSeconds) = 0;    // once per frame while the Settings tab is shown

    // ---- Face-button labels (Classic: Preferences::faceButtonStyle() / setFaceButtonStyle() and ButtonLabels.h's
    //      setFaceButtonStyle(), SettingsScreen.cpp "Face-button labels"). Values "xbox", "playstation", "nintendo".
    //      Setting it saves the preference and switches the labels at once; the new GUI follows through the look bridge.
    virtual std::string faceButtonStyle() const = 0;
    virtual void setFaceButtonStyle(const std::string &style) = 0;

    // ---- Which face button confirms: the bottom one (default) or the right one. Only the GUI's own navigation and the hints
    //      follow (Preferences::confirmOnRight(), Input::setConfirmOnRight()); the MiSTer's mappings are not changed.
    virtual bool confirmOnRight() const = 0;
    virtual void setConfirmOnRight(bool right) = 0;

    // ---- The controller list (Classic: ControllersScreen::refresh() / rebuildRows(), called when the screen opens, when
    //      Bluetooth is left, and when a device disappears during a test). refreshControllers() enumerates the devices and
    //      reads MiSTer.ini and the .map files once; controllers() is that cached result (no I/O, safe every frame).
    virtual void refreshControllers() = 0;
    // The connected controllers first, then the remembered ones that are not connected (connected == false), at most kHistoryMax
    // of those, the history of what refreshControllers() has seen. A remembered controller that is connected again is listed once.
    virtual const std::vector<ControllerInfo> &controllers() const = 0;
    static constexpr int kHistoryMax = 20;
    // Forgets every controller that is not connected. Mapping files and MiSTer.ini are not touched. False: nothing was changed.
    virtual bool clearControllerHistory() = 0;
    virtual bool bluetoothAvailable() const = 0;    // Bluetooth::adapterPresent(), sampled by refreshControllers()
    // The devices open right now, in memory only (Input::listDevices): the wizard's "still connected" check and the
    // Bluetooth new-device comparison. No file reads: ControllerInfo's file facts are not filled.
    virtual std::vector<ControllerInfo> listDevices() = 0;

    // ---- Raw state, one snapshot per call (call it once per frame).
    virtual PadSnapshot pad(int deviceId) = 0;
    // True while the mapping wizard captures: the host must not translate the pad into Actions (Classic:
    // ControllersScreen::wantsRawInput(); SettingsHost::rawInputWanted).
    virtual void setRawInputWanted(bool wanted) = 0;

    // ---- MiSTer.ini `deadzone=0x<vendor product>, <0-100>` (Classic: MisterIni::readDeadzone / writeDeadzone). Saving makes
    //      the mandatory backup first and writes atomically; false = nothing was changed.
    virtual bool readDeadzone(int deviceId, int &value) = 0;
    virtual bool saveDeadzone(int deviceId, int value) = 0;

    // ---- The device's .map file: the 32 slots the wizard sets (ControllerMap::read / write). readMapping() zeroes `slots` and
    //      returns false when there is no valid file; it reads the v4 file, or a v3 file when there is none. writeMapping()
    //      writes a v4 file atomically, without a backup: the 32 slots replace the first 32, the rest of an existing mapping
    //      (L2/R2/L3/R3, trigger axes, the trailer) is carried over unchanged.
    virtual bool readMapping(int deviceId, std::array<uint32_t, 38> &slots) = 0;
    virtual bool writeMapping(int deviceId, const std::array<uint32_t, 38> &slots) = 0;

    // ---- controller_unique_mapping (MiSTer.ini): the mapping is kept per controller and USB port, not per model. Reading
    //      is part of refreshControllers(); this tells whether it is on for any controller. Switching it needs a backup and
    //      a write to MiSTer.ini, and every mapping has to be made again afterwards (the file names change).
    virtual bool uniqueMappingOn() = 0;
    virtual bool setUniqueMapping(bool on) = 0;     // false: nothing was changed

    // ---- Bluetooth pairing (Classic: Bluetooth, the btpair process). All calls return at once except cancel, which may
    //      wait up to about half a second (a bounded wait, as Classic).
    virtual bool startBluetoothScan() = 0;                      // false: btpair could not be started
    virtual bool nextBluetoothLine(std::string &line) = 0;      // one line of btpair's output, non-blocking
    virtual void cancelBluetoothScan() = 0;                     // idempotent
    // How long a scan runs before the page gives up: Classic's placeholder 120 s (unmeasured). A service may shorten it
    // (the host runner, to reach the timeout page).
    virtual float bluetoothTimeoutSeconds() const { return 120.0f; }
};

}  // namespace patsgui
