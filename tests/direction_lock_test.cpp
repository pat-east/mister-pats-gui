// Host-side checks for src/host/DirectionLock.h: one direction at a time for the GUI's navigation, so an arcade lever that touches two
// switches (or springs back across another one) does not move the cursor twice. Build and run:  make -C tests

#include <cstdio>

#include "../src/host/DirectionLock.h"

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

using Dir = DirectionLock::Dir;
using Change = DirectionLock::Change;

bool same(const Change &c, Dir released, Dir pressed) { return c.released == released && c.pressed == pressed; }

// the held directions are named by letters: u d l r
Change at(DirectionLock &lock, long long ms, const char *held) {
    bool up = false, down = false, left = false, right = false;
    for (const char *p = held; *p; ++p) {
        if (*p == 'u') up = true;
        if (*p == 'd') down = true;
        if (*p == 'l') left = true;
        if (*p == 'r') right = true;
    }
    return lock.update(up, down, left, right, ms);
}

}  // namespace

int main() {
    {   // one direction: a press and a release
        DirectionLock l;
        check(same(at(l, 0, "r"), Dir::None, Dir::Right), "a push to the right is a Right press");
        check(same(at(l, 10, "r"), Dir::None, Dir::None), "the same state again changes nothing");
        check(same(at(l, 500, ""), Dir::Right, Dir::None), "letting go is a Right release");
        check(l.owner() == Dir::None, "and nobody owns the lever");
    }
    {   // the first report: right, and the up switch closes as well
        DirectionLock l;
        at(l, 0, "r");
        Change c = at(l, 5, "ur");
        check(same(c, Dir::None, Dir::None) && c.ignored == Dir::Up && !c.rebound, "up closes while right is held: ignored (and reported)");
        check(l.owner() == Dir::Right, "right keeps the lever");
        check(same(at(l, 200, "u"), Dir::Right, Dir::None), "right opens first on the way back: only the Right release");
        check(l.owner() == Dir::None, "the leftover up switch does not become a move");
        check(same(at(l, 260, ""), Dir::None, Dir::None), "and its release is silent");
        check(same(at(l, 700, "u"), Dir::None, Dir::Up), "a later push up is an Up press again");
    }
    {   // the other order: up closes a hair before right
        DirectionLock l;
        check(same(at(l, 0, "u"), Dir::None, Dir::Up), "up first owns the lever");
        check(same(at(l, 5, "ur"), Dir::None, Dir::None), "right closes after: ignored");
        check(same(at(l, 300, "r"), Dir::Up, Dir::None), "up opens: only the Up release, right stays ignored");
        check(same(at(l, 400, ""), Dir::None, Dir::None), "everything let go: silent");
    }
    {   // the rebound window: the lever springs back across another switch
        DirectionLock l;
        at(l, 0, "d");
        check(same(at(l, 300, ""), Dir::Down, Dir::None), "down is let go");
        Change c = at(l, 330, "l");
        check(same(c, Dir::None, Dir::None) && c.ignored == Dir::Left && c.rebound && c.sinceRelease == 30, "left 30 ms later is the spring-back: ignored and reported");
        check(same(at(l, 360, ""), Dir::None, Dir::None), "and its release is silent");
        check(same(at(l, 420, "l"), Dir::None, Dir::Left), "a push left after that is a move");
    }
    {   // outside the window a different direction is a move; the same direction is a move at once
        DirectionLock l;
        at(l, 0, "d");
        at(l, 300, "");
        check(same(at(l, 300 + DirectionLock::kReboundMs, "l"), Dir::None, Dir::Left), "left exactly at the end of the window is a move");
        DirectionLock t;
        at(t, 0, "d");
        at(t, 40, "");
        check(same(at(t, 60, "d"), Dir::None, Dir::Down), "tapping down again within the window is a move (the same direction)");
    }
    {   // left after right through the middle, and a flip within one update (an analogue stick)
        DirectionLock l;
        at(l, 0, "r");
        at(l, 100, "");
        check(same(at(l, 400, "l"), Dir::None, Dir::Left), "left after right through the middle, later: a Left press");
        check(same(at(l, 410, "r"), Dir::Left, Dir::Right), "a flip within one update: release, then press (not a spring-back)");
    }
    {   // both held in the very first update: a fixed order decides and the other is ignored
        DirectionLock l;
        const Change c = at(l, 0, "ul");
        check(c.pressed == Dir::Up && l.owner() == Dir::Up, "two at once: up wins (fixed order)");
        check(same(at(l, 50, "l"), Dir::Up, Dir::None), "and the left that was held stays ignored");
    }
    {   // reset (events were dropped, the pad went away)
        DirectionLock l;
        at(l, 0, "r");
        at(l, 5, "ur");
        l.reset();
        check(l.owner() == Dir::None, "reset: nobody owns the lever");
        check(same(at(l, 6, "u"), Dir::None, Dir::Up), "reset: nothing stays ignored and no window is open");
    }
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
