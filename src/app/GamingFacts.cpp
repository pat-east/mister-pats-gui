#include "app/GamingFacts.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <random>
#include <vector>

#include "ui-framework/kit/Primitives.h"

namespace patsgui {
namespace gamingfacts {
namespace {

// Short (three lines on a CRT at most) and checkable.
const char *const kFacts[] = {
    "The Konami Code first worked in Gradius on the NES, released in 1986.",
    "Mario was called Jumpman in the arcade game Donkey Kong.",
    "Donkey Kong was planned as a Popeye game until the license fell through.",
    "Toru Iwatani has said a pizza with a slice missing inspired the shape of Pac-Man.",
    "Pac-Man was called Puck Man in Japan.",
    "Each of the four ghosts in Pac-Man chases you by its own rule.",
    "Level 256 of Pac-Man is broken because a number overflows.",
    "The Space Invaders speed up because the machine has fewer of them to draw.",
    "Nintendo was founded in 1889 and first made playing cards.",
    "The name Sega is short for Service Games.",
    "Atari's first big hit was Pong, released in 1972.",
    "The Atari 2600 was first sold as the Video Computer System.",
    "Warren Robinett hid his name in a secret room of Adventure on the Atari 2600.",
    "Activision was founded in 1979 by programmers who had left Atari.",
    "In 2014, old Atari cartridges were dug out of a landfill in New Mexico.",
    "Alexey Pajitnov created Tetris in Moscow in 1984.",
    "The Game Boy came with Tetris in North America and Europe.",
    "The NES appeared in Japan in 1983 as the Family Computer, or Famicom.",
    "The second controller of the original Famicom has a built-in microphone.",
    "Clouds and bushes in Super Mario Bros. are the same shape in different colors.",
    "Luigi made his first appearance in Mario Bros. in 1983.",
    "The NES Zapper looks for light on the screen, so Duck Hunt needs a CRT.",
    "In Duck Hunt, a second controller can steer the ducks in Game A.",
    "The NES cartridge of The Legend of Zelda keeps saves with a small battery.",
    "Finish the first Metroid fast enough and Samus turns out to be a woman.",
    "Miyamoto's walks in the countryside as a child inspired The Legend of Zelda.",
    "Kirby's round shape began as a placeholder drawing.",
    "Miyamoto wanted Mario to ride an animal long before Yoshi arrived.",
    "The PlayStation began as a CD drive Sony developed for the Super Nintendo.",
    "The Sega Saturn has two main processors.",
    "The memory card of the Dreamcast, the VMU, has its own screen and buttons.",
    "The Dreamcast was sold with a built-in modem.",
    "The Sega Mega Drive is called Genesis in North America.",
    "With an adapter, the Mega Drive plays Master System games.",
    "With an adapter, the Game Gear plays Master System games.",
    "The blue of Sonic the Hedgehog matches the blue of the Sega logo.",
    "The PC Engine was sold in North America as the TurboGrafx-16.",
    "The Neo Geo home console uses the same hardware as SNK's arcade machines.",
    "A Neo Geo memory card could carry a save from the arcade to your home.",
    "Atari advertised the Jaguar as a 64-bit console.",
    "The Atari Lynx was the first handheld with a color LCD.",
    "The Vectrex has its own screen and draws its pictures with lines.",
    "The Virtual Boy shows its pictures in red on black.",
    "Star Fox 64 came with the Rumble Pak in the box.",
    "The Nintendo 64 stayed with cartridges when its rivals used CDs.",
    "The Commodore 64 is often listed as the best-selling single computer model.",
    "Musicians still use the SID, the sound chip of the Commodore 64.",
    "The Amiga 1000 has the signatures of its makers moulded inside the case.",
    "Among the signatures inside the Amiga 1000 is a dog's paw print.",
    "Many ZX Spectrum games were loaded from ordinary audio cassettes.",
    "The moves in Prince of Persia were traced from video of its creator's brother.",
    "Eric Chahi made Another World almost entirely on his own.",
    "The shareware episode of Doom was free to copy and pass on.",
    "Sword fights in The Secret of Monkey Island are won with insults.",
    "Myst was one of the games that made people buy a CD-ROM drive.",
    "Lemmings came from DMA Design, the studio that later made Grand Theft Auto.",
    "The multiplayer mode of GoldenEye 007 was added late in development.",
    "Combos in Street Fighter II grew out of something the makers had not planned.",
    "Final Fight started out under the title Street Fighter \'89.",
    "Mortal Kombat was first planned around the actor Jean-Claude Van Damme.",
    "Reptile was a hidden fighter in the first Mortal Kombat.",
    "Gunpei Yokoi led the work on both the Game & Watch and the Game Boy.",
    "Nintendo's cross-shaped D-pad appeared on the Game & Watch Donkey Kong.",
    "Satoshi Tajiri's childhood hobby of collecting insects led to Pok\xC3\xA9mon.",
    "Clefairy was considered as the mascot of Pok\xC3\xA9mon before Pikachu.",
    "MissingNo. in Pok\xC3\xA9mon Red and Blue is a glitch that became famous.",
    "Bandai released the Tamagotchi, a pet on a keychain, in 1996.",
    "In Europe, Contra became Probotector, with robots instead of soldiers.",
    "Castlevania is called Akumajo Dracula in Japan.",
    "Mega Man is called Rockman in Japan.",
    "Resident Evil is called Biohazard in Japan.",
    "Ridge Racer on the PlayStation lets you play Galaxian while it loads.",
    "Namco once held a patent on mini games during loading screens.",
    "Metal Gear Solid hides a radio frequency on the back of its own case.",
    "Psycho Mantis in Metal Gear Solid reads what is on your memory card.",
    "Elite put eight galaxies into a BBC Micro with 32 KB of memory.",
    "Pitfall! on the Atari 2600 fits into 4 kilobytes.",
    "The whole of Super Mario Bros. fits into 40 kilobytes.",
};
constexpr int kCount = int(sizeof(kFacts) / sizeof(kFacts[0]));

double (*clockForTests)() = nullptr;
double now() {
    if (clockForTests) return clockForTests();
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Run {
    bool running = false, asked = false;
    double start = 0.0;
    int turn = -1;        // the turn `current` was drawn for
    int current = -1;     // index into kFacts
    int shown = -1;       // what the last frame showed; -1: nothing
} run;

// The next card of a shuffled deck; a new shuffle when it is used up.
int draw() {
    static std::mt19937 random(std::random_device{}() ^ unsigned(std::time(nullptr)));
    static std::vector<int> deck;
    if (deck.empty()) {
        for (int i = 0; i < kCount; ++i) deck.push_back(i);
        std::shuffle(deck.begin(), deck.end(), random);
    }
    const int card = deck.back();
    deck.pop_back();
    return card;
}

// The fact that is due now, -1 for none.
int due() {
    if (!run.running) return -1;
    const int turn = turnAt(now() - run.start);
    if (turn < 0) return -1;
    if (turn != run.turn) {
        run.turn = turn;
        run.current = draw();
    }
    return run.current;
}

std::string note() {
    if (!run.running) {
        run.running = true;
        run.start = now();
        run.turn = -1;
    }
    run.asked = true;
    run.shown = due();
    if (run.shown < 0) return std::string();
    return std::string("This takes some time, hang on!\nDid you know ... ") + kFacts[run.shown];
}

}  // namespace

int turnAt(double seconds) {
    if (seconds < kFirst) return -1;
    const double since = seconds - kFirst, cycle = kShown + kRest;
    const int turn = int(since / cycle);
    return since - turn * cycle < kShown ? turn : -1;
}

int count() { return kCount; }
const char *fact(int index) { return index >= 0 && index < kCount ? kFacts[index] : ""; }

void beginFrame(bool developerMode) {
    ui::setProcessNote(developerMode ? &note : nullptr);
    if (!developerMode) run = Run();
    run.asked = false;
}

void endFrame() {
    if (!run.asked) run = Run();
}

bool changed() { return run.running && due() != run.shown; }

void setClock(double (*clock)()) {
    clockForTests = clock;
    run = Run();
}

}  // namespace gamingfacts
}  // namespace patsgui
