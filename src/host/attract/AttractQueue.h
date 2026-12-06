#pragma once

// The queue the GUI hands to `mister-gui --attract`: one text file in RAM (/tmp/mister-attract/queue) that says what to start and in which order.
// This file is part of the lean helper (docs: _vnext/ATTRACT-MODE.md): standard library only, no GUI or device headers.

#include <string>
#include <vector>

namespace attract {

struct Entry {
    enum class Kind { Mgl, Mra };
    std::string name;     // shown nowhere in the helper; kept for the log and the hand-off to the history
    std::string system;
    Kind kind = Kind::Mgl;
    std::string path;     // the game's own path (ROM, or the .mra), for the hand-off to the GUI's history
    std::string value;    // Kind::Mgl: the complete MGL text; Kind::Mra: the .mra path to load
};

struct Queue {
    int gameTimeSec = 300;        // time per game (the helper never goes below kMinGameTimeSec)
    bool firstLoaded = false;     // the GUI has already started entries[0] (as for any game, so the Main never sees the GUI end in the menu core)
    bool confirmOnRight = false;  // the GUI's "confirm on the right face button" choice: which button counts as "A"
    std::vector<Entry> entries;
};

constexpr int kMinGameTimeSec = 180;

std::string serializeQueue(const Queue &queue);
bool parseQueue(const std::string &text, Queue &out);

// Written to a temporary file and renamed, so a reader never sees half a queue.
bool writeQueueFile(const std::string &path, const Queue &queue);
bool readQueueFile(const std::string &path, Queue &out);

}  // namespace attract
