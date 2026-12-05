#pragma once

// Whether an ABS axis is an analogue trigger, and where it counts as pulled. ABS_Z and ABS_RZ carry the triggers on one pad and a stick or an
// unused, floating input on the next. A trigger rests at its minimum and only climbs; anything that rests in the middle is not one. An arcade
// encoder (DragonRise 0079:0006) has an ABS_Z of 0..255 that rests around 127 and wanders by several counts: taken for a trigger with the
// threshold at 127 it "pulled" and let go all the time, and each pull moved the list a letter back.
//
// Returns the value from which the trigger counts as pulled, or 0 when the axis is not a trigger. `rest` is the reading when the pad was opened.

inline int triggerThreshold(int minimum, int maximum, int rest) {
    if (minimum != 0 || maximum <= 0) return 0;               // a range that does not start at zero is a stick
    if (rest * 4 > maximum) return 0;                         // resting above a quarter of the range: not at its minimum
    return maximum / 2;
}

// Hysteresis: once pulled, a trigger counts as pulled until it falls below half the threshold, so noise around the threshold does not chatter.
inline bool triggerPulled(bool wasPulled, int value, int threshold) {
    return wasPulled ? value >= threshold / 2 : value >= threshold;
}
