#pragma once

// Something to read while a process runs, shown in the developer mode only (the owner reads the facts first): from 30 seconds
// on a fact for 20 seconds, 10 seconds of rest, the next one. In random order, none twice before all were shown.
//
// The clock belongs to the screen: a frame in which a view of a running process asks for the note keeps it going, a frame
// without one ends it (src/ui-framework/kit/Primitives.h, setProcessNote).

#include <string>

namespace patsgui {
namespace gamingfacts {

constexpr double kFirst = 30.0, kShown = 20.0, kRest = 10.0;

// Which fact of a running process is due after `seconds`: 0, 1, ...; -1: none.
int turnAt(double seconds);

int count();
const char *fact(int index);

// Around every frame. beginFrame() switches the note on or off.
void beginFrame(bool developerMode);
void endFrame();
// The note of the running process is another one by now: the screen has to be drawn again.
bool changed();

// For the tests: the time in seconds instead of the steady clock (null: the clock again).
void setClock(double (*now)());

}  // namespace gamingfacts
}  // namespace patsgui
