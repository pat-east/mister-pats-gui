#pragma once

#include <cstdint>

// One direction at a time per device, for the GUI's navigation (the GUI never needs a diagonal).
//
// An arcade lever is four micro switches, and a push to the right that is a little off touches the up or down switch as well. The
// controller then reports two directions at once, and each of them used to move the cursor (right, then up) and the last one
// pressed was the one that auto-repeated. A threshold ("dead zone") cannot help with that: a switch is on or off, there is no
// amount to compare.
//
// The rule: the first direction pressed owns the device until it is let go. A direction pressed while another one is held is
// ignored, and stays ignored until it has been let go once: when the lever returns to the middle, the switch that was touched
// by accident often opens a moment after the main one, and that must not become a move of its own. The price: rolling the lever
// from one direction straight into another, without letting the first go, does not work; a lever that goes from right to up
// through the middle does.
//
// A lever also springs back and can touch another switch for a few milliseconds on its way to the middle (overshoot, bounce). So a
// different direction that goes down in a LATER update within kReboundMs after the owner was let go is ignored too (until it was let
// go once). The same direction pressed again is allowed at any time (tapping), and so is a direction that arrives in the very update
// that releases the owner (an analogue stick flicked from one side to the other).

class DirectionLock {
public:
    enum class Dir { None, Up, Down, Left, Right };

    // How long after letting go of the owner a different direction is taken for the lever springing back.
    static constexpr int64_t kReboundMs = 80;

    struct Change {
        Dir released = Dir::None;   // the owner was let go: its release comes first
        Dir pressed = Dir::None;    // the new owner: its press comes second
        Dir ignored = Dir::None;    // a direction that went down and was ignored (for the debug log)
        bool rebound = false;       // ...because it came within kReboundMs of the release (false: another direction was held)
        int64_t sinceRelease = 0;   // ...how many ms after the release
    };

    // The directions held on the device right now (hat, axes and the like merged) and the time in ms. Returns what changed for the one owner.
    Change update(bool up, bool down, bool left, bool right, int64_t nowMs) {
        const bool held[4] = {up, down, left, right};
        const bool wasHeld[4] = {heldBefore_[0], heldBefore_[1], heldBefore_[2], heldBefore_[3]};
        Change change;
        for (int i = 0; i < 4; ++i)
            if (!held[i]) ignored_[i] = false;                  // let go: allowed again
        bool releasedNow = false;
        if (owner_ >= 0 && !held[owner_]) {
            change.released = dir(owner_);
            lastOwner_ = owner_;
            releasedAt_ = nowMs;
            owner_ = -1;
            releasedNow = true;
        }
        if (owner_ < 0) {
            for (int i = 0; i < 4; ++i) {
                if (!held[i] || ignored_[i]) continue;
                const bool fresh = !wasHeld[i];
                if (fresh && !releasedNow && lastOwner_ >= 0 && i != lastOwner_ && nowMs - releasedAt_ < kReboundMs) {
                    ignored_[i] = true;                         // the lever springing back, not a move
                    change.ignored = dir(i);
                    change.rebound = true;
                    change.sinceRelease = nowMs - releasedAt_;
                    continue;
                }
                owner_ = i;
                change.pressed = dir(i);
                break;
            }
        }
        for (int i = 0; i < 4; ++i)
            if (held[i] && i != owner_ && !ignored_[i]) {       // held while another one owns the device (or was left over)
                ignored_[i] = true;
                if (change.ignored == Dir::None && !wasHeld[i]) change.ignored = dir(i);
            }
        for (int i = 0; i < 4; ++i) heldBefore_[i] = held[i];
        return change;
    }

    Dir owner() const { return owner_ < 0 ? Dir::None : dir(owner_); }
    void reset() {
        owner_ = -1;
        lastOwner_ = -1;
        for (bool &i : ignored_) i = false;
        for (bool &i : heldBefore_) i = false;
    }

private:
    static Dir dir(int i) {
        static const Dir all[4] = {Dir::Up, Dir::Down, Dir::Left, Dir::Right};
        return all[i];
    }
    int owner_ = -1;
    int lastOwner_ = -1;        // the last owner that was let go (for the rebound window)
    int64_t releasedAt_ = 0;
    bool ignored_[4] = {false, false, false, false};
    bool heldBefore_[4] = {false, false, false, false};
};
