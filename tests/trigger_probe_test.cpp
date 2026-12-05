// Host-side checks for src/host/TriggerProbe.h: what counts as an analogue trigger, so that the floating ABS_Z of an arcade encoder does not
// pull "a letter back" all the time. Build and run:  make -C tests

#include <cstdio>
#include <initializer_list>

#include "../src/host/TriggerProbe.h"

namespace {
int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}
}  // namespace

int main() {
    check(triggerThreshold(0, 255, 0) == 127, "a trigger 0..255 resting at 0 is a trigger, pulled from 127");
    check(triggerThreshold(0, 1023, 0) == 511, "a trigger 0..1023 resting at 0 is a trigger");
    check(triggerThreshold(0, 255, 12) == 127, "a trigger that rests a little above zero still is one");
    check(triggerThreshold(0, 255, 133) == 0, "DragonRise ABS_Z, 0..255 resting at 133, is not a trigger");
    check(triggerThreshold(0, 255, 125) == 0, "DragonRise ABS_Z at 125 is not a trigger either");
    check(triggerThreshold(0, 255, 127) == 0, "an axis centred at 127 (ABS_RZ of the encoder) is not a trigger");
    check(triggerThreshold(-32768, 32767, -32768) == 0, "a stick range is not a trigger");
    check(triggerThreshold(0, 0, 0) == 0, "an axis without a range is not a trigger");
    check(triggerThreshold(0, 255, 255) == 0, "an axis resting at its maximum is not a trigger");

    // noise around the threshold must not chatter
    const int threshold = 127;
    bool pulled = false;
    int changes = 0;
    for (int value : {120, 126, 128, 126, 129, 125, 130, 124}) {
        const bool next = triggerPulled(pulled, value, threshold);
        if (next != pulled) ++changes;
        pulled = next;
    }
    check(changes == 1, "noise around the threshold pulls once and stays pulled (hysteresis)");
    check(!triggerPulled(true, 50, threshold) && triggerPulled(true, 64, threshold), "it lets go below half the threshold");
    check(!triggerPulled(false, 126, threshold) && triggerPulled(false, 127, threshold), "and is pulled from the threshold");
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
