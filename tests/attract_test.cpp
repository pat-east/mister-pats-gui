// Host-side checks for the attract mode's lean helper: the queue file, the input classifier and the runner's rules
// (src/host/attract/, docs: _vnext/ATTRACT-MODE.md). Build and run:  make -C tests

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "attract/AttractInput.h"
#include "attract/AttractQueue.h"
#include "attract/AttractRunner.h"

using namespace attract;

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-92s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

struct FakeEnv : Env {
    long long now = 0;
    std::string core = "MENU";
    bool sendOk = true;
    std::vector<std::string> loads;
    std::map<std::string, std::string> files;
    std::vector<std::string> logs;
    long long nowMs() override { return now; }
    bool loadCore(const std::string &path) override { loads.push_back(path); return sendOk; }
    std::string coreName() override { return core; }
    bool writeFile(const std::string &path, const std::string &content) override { files[path] = content; return true; }
    void log(const std::string &line) override { logs.push_back(line); }
};

Queue makeQueue(int games, int seconds = 300) {
    Queue queue;
    queue.gameTimeSec = seconds;
    for (int i = 0; i < games; ++i) {
        Entry entry;
        entry.name = "Game " + std::to_string(i);
        entry.system = i % 2 ? "SNES" : "Arcade";
        entry.kind = i % 2 ? Entry::Kind::Mgl : Entry::Kind::Mra;
        entry.path = "/media/fat/games/" + std::to_string(i);
        entry.value = i % 2 ? "<mgl " + std::to_string(i) + "/>" : "/media/fat/_Arcade/g" + std::to_string(i) + ".mra";
        queue.entries.push_back(entry);
    }
    return queue;
}

// Lets the game come up: the core name changes and the settle time passes.
void comeUp(FakeEnv &env, Runner &runner, const char *core = "SNES") {
    env.core = core;
    env.now += 3000;
    runner.tick();
}

}  // namespace

int main() {
    {   // the queue file
        Queue queue = makeQueue(3, 600);
        queue.confirmOnRight = true;
        queue.entries[1].name = "Tab\tand\nnewline \\ back";
        queue.entries[1].value = "<a>\n\t<b/>\n</a>\n";
        Queue back;
        check(parseQueue(serializeQueue(queue), back), "a queue parses back");
        check(back.entries.size() == 3 && back.gameTimeSec == 600 && back.confirmOnRight, "its header fields survive");
        check(back.entries[1].name == queue.entries[1].name && back.entries[1].value == queue.entries[1].value,
              "tabs, newlines and backslashes survive");
        check(back.entries[0].kind == Entry::Kind::Mra && back.entries[1].kind == Entry::Kind::Mgl, "the kinds survive");
        Queue bad;
        check(!parseQueue("something else\n", bad), "a file with another header is refused");
        check(parseQueue("mister-attract-queue 1\ng\tonly\ttwo\n", bad) && bad.entries.empty(), "a broken entry line is skipped");
    }
    {   // buttons
        using C = DeviceClassifier;
        check(C::classifyKey(code::kBtnStart, false) == Action::Play, "Start plays");
        check(C::classifyKey(code::kBtnSouth, false) == Action::Play, "A (bottom face button) plays");
        check(C::classifyKey(code::kBtnEast, false) == Action::Back, "the right face button goes back when A is at the bottom");
        check(C::classifyKey(code::kBtnEast, true) == Action::Play, "the right face button plays when the user confirms on the right");
        check(C::classifyKey(code::kBtnSouth, true) == Action::Back, "and then the bottom one goes back");
        check(C::classifyKey(code::kBtnSelect, false) == Action::Next, "Select is the next game");
        check(C::classifyKey(code::kBtnMode, false) == Action::Menu, "the guide button is the menu button");
        check(C::classifyKey(code::kKeyF12, false) == Action::Menu, "F12 is the menu key");
        check(C::classifyKey(code::kKeyEnter, false) == Action::Play && C::classifyKey(code::kKeyTab, false) == Action::Next,
              "Enter plays and Tab is next on a keyboard");
        check(C::classifyKey(0x130 + 7, false) == Action::Back, "any other button goes back");
        check(C::classifyKey(code::kBtnMouse, false) == Action::Back, "a mouse click goes back");

        DeviceClassifier pad(false, false);
        check(pad.key(code::kBtnStart, 1) == Action::Play, "a press is classified");
        check(pad.key(code::kBtnStart, 0) == Action::None && pad.key(code::kBtnStart, 2) == Action::None, "release and repeat are not");

        DeviceClassifier held(false, false);
        held.markKeyHeld(code::kBtnSouth);
        check(held.key(code::kBtnSouth, 1) == Action::None, "a button held at open time does not count");
        held.key(code::kBtnSouth, 0);
        check(held.key(code::kBtnSouth, 1) == Action::Play, "but counts after it was let go once");

        DeviceClassifier generic(true, false);
        check(generic.key(code::kBtnTrigger + 7, 1) == Action::Play, "an eight-button joystick's button 7 is Start");
        check(generic.key(code::kBtnTrigger + 6, 1) == Action::Next, "and button 6 is Select");
        check(generic.key(code::kBtnTrigger + 0, 1) == Action::Play, "and button 0 is the bottom face button");
        check(generic.key(code::kBtnTrigger + 2, 1) == Action::Back, "and the others go back");
    }
    {   // directions
        DeviceClassifier lever(false, false);
        lever.addAxis(code::kAbsX, 0, 255, 127);
        lever.addAxis(code::kAbsY, 0, 255, 127);
        check(lever.abs(code::kAbsX, 130) == Action::None, "an axis near its centre is not a direction");
        check(lever.abs(code::kAbsX, 255) == Action::Back, "a firm push is a direction (back)");
        check(lever.abs(code::kAbsX, 255) == Action::None, "which counts once");
        check(lever.abs(code::kAbsX, 127) == Action::None && lever.abs(code::kAbsX, 0) == Action::Back, "and again in the other direction");

        DeviceClassifier drift(false, false);
        drift.addAxis(code::kAbsRx, -32768, 32767, 0);
        check(drift.abs(code::kAbsRx, 3000) == Action::None && drift.abs(code::kAbsRx, -5000) == Action::None, "stick drift is not a direction");

        DeviceClassifier heldAxis(false, false);
        heldAxis.addAxis(code::kAbsX, 0, 255, 255);
        check(heldAxis.abs(code::kAbsX, 255) == Action::None, "an axis held at open time waits for a release");
        heldAxis.abs(code::kAbsX, 127);
        check(heldAxis.abs(code::kAbsX, 0) == Action::Back, "then counts");

        DeviceClassifier trigger(false, false);
        trigger.addAxis(code::kAbsZ, 0, 255, 0);
        check(trigger.abs(code::kAbsZ, 40) == Action::None, "a trigger pulled a little is nothing");
        check(trigger.abs(code::kAbsZ, 200) == Action::Back, "a trigger pulled half way is a button (back)");

        DeviceClassifier hat(false, false);
        check(hat.abs(code::kAbsHat0X, -1) == Action::Back && hat.abs(code::kAbsHat0X, 0) == Action::None, "a D-pad press is a direction");
        check(hat.abs(code::kAbsHat0X, 1) == Action::Back, "the other side as well");

        DeviceClassifier throttle(false, false);
        throttle.addAxis(0x06, 0, 255, 0);
        check(throttle.abs(0x06, 255) == Action::None, "a throttle or wheel axis is ignored");
    }
    {   // the runner: a game after another
        FakeEnv env;
        Runner runner(makeQueue(4), "/tmp/w", 1, env);
        runner.start();
        check(env.loads.size() == 1 && env.loads[0] == "/media/fat/_Arcade/g0.mra", "the first game (an MRA) is loaded directly");
        comeUp(env, runner);
        env.now += 100000; runner.tick();
        check(env.loads.size() == 1, "nothing changes before the game time");
        env.now += 201000; runner.tick();
        check(env.loads.size() == 2 && env.loads[1] == "/tmp/w/current.mgl" && env.files["/tmp/w/current.mgl"] == "<mgl 1/>",
              "after the game time the next game starts (an MGL is written to the work file and loaded)");
        comeUp(env, runner);
        check(!runner.finished(), "and it keeps going");
    }
    {   // the GUI started the first game itself
        FakeEnv env;
        Queue queue = makeQueue(3);
        queue.firstLoaded = true;
        Queue parsed;
        check(parseQueue(serializeQueue(queue), parsed) && parsed.firstLoaded, "the started flag survives the file");
        Runner runner(queue, "/tmp/w", 1, env);
        runner.start();
        check(env.loads.empty() && !runner.finished(), "the helper loads nothing at its start");
        env.core = "SNES";
        env.now += 3000;
        runner.onAction(Action::Play);
        check(runner.outcome() == Outcome::Play && env.files["/tmp/w/played"].find("Game 0") == 0, "and Start keeps the game the GUI started");
        FakeEnv later;
        Runner second(queue, "/tmp/w", 1, later);
        second.start();
        later.core = "SNES"; later.now += 3000; second.tick();
        later.now += 20000; second.tick();                 // the load window is over
        later.now += 301000; second.tick();
        check(later.loads.size() == 1 && later.files["/tmp/w/current.mgl"] == "<mgl 1/>", "after the game time the second entry follows");
    }
    {   // minimum game time
        FakeEnv env;
        Runner runner(makeQueue(3, 10), "/tmp/w", 1, env);
        runner.start();
        comeUp(env, runner);
        env.now += 60000; runner.tick();
        check(env.loads.size() == 1, "a game time under three minutes is raised to three minutes");
        env.now += 130000; runner.tick();
        check(env.loads.size() == 2, "and the game changes after it");
    }
    {   // Start / A
        FakeEnv env;
        Runner runner(makeQueue(3), "/tmp/w", 1, env);
        runner.start();
        comeUp(env, runner);
        runner.onAction(Action::Play);
        check(runner.outcome() == Outcome::Play && env.loads.size() == 1, "Start ends the rotation and loads nothing");
        check(env.files["/tmp/w/played"].find("Game 0") == 0, "the kept game is handed over for the history");
        env.now += 10000000; runner.tick();
        check(env.loads.size() == 1, "and nothing changes any more");
    }
    {   // Select
        FakeEnv env;
        Runner runner(makeQueue(4), "/tmp/w", 1, env);
        runner.start();
        env.core = "SNES";
        env.now += 5000;
        runner.onAction(Action::Next);
        check(env.loads.size() == 1, "Select within eight seconds of a load is ignored");
        env.now += 4000;
        runner.onAction(Action::Next);
        check(env.loads.size() == 2, "later it loads the next game");
        runner.onAction(Action::Next);
        check(env.loads.size() == 2, "and right after that load it is ignored again");
    }
    {   // settle time, back and the menu key
        FakeEnv env;
        Runner runner(makeQueue(3), "/tmp/w", 1, env);
        runner.start();
        env.now += 1000;
        runner.onAction(Action::Back);
        check(!runner.finished(), "input in the first two seconds after a load is ignored");
        env.core = "SNES";
        env.now += 2000;
        runner.onAction(Action::Back);
        check(runner.outcome() == Outcome::Back && env.loads.back() == kMenuCore, "another button loads the menu core and ends");
        check(env.files.count("/tmp/w/played") == 0, "and keeps nothing for the history");

        FakeEnv env2;
        Runner second(makeQueue(3), "/tmp/w", 1, env2);
        second.start();
        env2.core = "SNES";
        env2.now += 3000;
        second.onAction(Action::Menu);
        check(second.outcome() == Outcome::Menu && env2.loads.size() == 1, "the menu key ends the rotation and the game stays");
    }
    {   // the player leaves through the OSD
        FakeEnv env;
        Runner runner(makeQueue(3), "/tmp/w", 1, env);
        runner.start();
        comeUp(env, runner);
        env.now += 30000; env.core = "MENU"; runner.tick();
        check(runner.outcome() == Outcome::MenuReturned && env.loads.size() == 1, "the menu core coming back ends the helper without a load");
        FakeEnv env2;
        Runner later(makeQueue(3), "/tmp/w", 1, env2);
        later.start();
        comeUp(env2, later);
        env2.now += 30000; later.tick();       // the load window is over
        env2.core = "MENU"; env2.now += 1000; later.tick();
        check(later.outcome() == Outcome::MenuReturned, "also after the load window");
    }
    {   // a game that does not start
        FakeEnv env;
        Runner runner(makeQueue(6), "/tmp/w", 1, env);
        runner.start();
        env.now += 16000; runner.tick();                 // still the menu core after the window
        check(runner.strikes() == 1 && env.loads.size() == 2, "a game that leaves the menu core showing is a strike, the next one is loaded");
        env.now += 16000; runner.tick();
        check(runner.strikes() == 2 && env.loads.size() == 3, "a second strike loads the third");
        env.now += 16000; runner.tick();
        check(runner.outcome() == Outcome::Failed, "three strikes in a row stop it (the menu core is showing)");
        check(env.loads.size() == 3, "without another load");
    }
    {   // a started game clears the strikes
        FakeEnv env;
        Runner runner(makeQueue(6), "/tmp/w", 1, env);
        runner.start();
        env.now += 16000; runner.tick();
        check(runner.strikes() == 1, "one strike");
        comeUp(env, runner);
        env.now += 16000; runner.tick();
        check(runner.strikes() == 0 && !runner.finished(), "a game that starts clears it");
    }
    {   // the FIFO cannot be opened
        FakeEnv env;
        env.sendOk = false;
        Runner runner(makeQueue(6), "/tmp/w", 1, env);
        runner.start();
        check(runner.outcome() == Outcome::Failed && env.loads.size() == 3, "a command that cannot be sent is tried for three games, then stops");
    }
    {   // an empty queue and the rounds
        FakeEnv env;
        Runner runner(makeQueue(0), "/tmp/w", 1, env);
        runner.start();
        check(runner.outcome() == Outcome::NothingToPlay && env.loads.empty(), "an empty queue plays nothing");

        FakeEnv env2;
        Runner rounds(makeQueue(3), "/tmp/w", 7, env2);
        rounds.start();
        std::string previous;
        bool repeated = false;
        for (int i = 0; i < 40; ++i) {
            comeUp(env2, rounds);
            const std::string name = env2.loads.back() == "/tmp/w/current.mgl" ? env2.files["/tmp/w/current.mgl"] : env2.loads.back();
            if (name == previous) repeated = true;
            previous = name;
            env2.now += 400000; rounds.tick();
        }
        check(!repeated && !rounds.finished(), "after the last entry it reshuffles and never repeats the same game in a row");
    }
    std::printf("\n%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
