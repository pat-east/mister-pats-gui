// Host-side checks for how Library::organizeGames groups the versions of a game, here the MSU-1 patches that carry a shorter name than the game.
// Build and run:  make -C tests

#include <cstdio>
#include <string>
#include <vector>

#include "../src/device/Library.h"

namespace {
int failures = 0;
void check(bool ok, const char *what) {
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) ++failures;
}
Game game(const std::string &name) {
    Game g;
    g.name = name;
    g.path = "/media/usb0/games/snes/" + name + ".zip";
    return g;
}
const Game *find(const std::vector<Game> &games, const std::string &name) {
    for (const Game &g : games) if (g.name == name) return &g;
    return nullptr;
}
}  // namespace

int main() {
    GameSystem snes;
    snes.name = "SNES";

    {
        const std::vector<Game> out = Library::organizeGames(snes, {game("R-Type III - The Third Lightning (USA)"), game("R-Type III (USA) (MSU1)"), game("Super R-Type (USA)")});
        const Game *rtype = find(out, "R-Type III - The Third Lightning");
        check(out.size() == 2 && rtype && rtype->versions.size() == 2, "R-Type III: the MSU-1 file is a version of the long-named game");
        check(!find(out, "R-Type III"), "...and has no game of its own");
        check(find(out, "Super R-Type") != nullptr, "an unrelated title stays alone");
    }
    {
        const std::vector<Game> out = Library::organizeGames(snes, {game("Axelay (USA)"), game("Axelay (USA) (MSU1)")});
        check(out.size() == 1 && out[0].versions.size() == 2, "the same title with an MSU-1 tag: as before");
    }
    {   // Not every shorter name is an MSU-1 patch of the longer game.
        const std::vector<Game> out = Library::organizeGames(snes, {game("Mega Man X (USA)"), game("Mega Man X - Special (USA)")});
        check(out.size() == 2, "without an MSU-1 file two titles stay two games");
        const std::vector<Game> out2 = Library::organizeGames(snes, {game("Mega Man X (USA)"), game("Mega Man X (USA) (MSU1)"), game("Mega Man X - Special (USA)")});
        check(out2.size() == 2, "a short title that has files of its own is not merged");
        const std::vector<Game> out3 = Library::organizeGames(snes, {game("Mega Man (USA) (MSU1)"), game("Mega Man - A (USA)"), game("Mega Man - B (USA)")});
        check(out3.size() == 3, "two possible games: nothing is guessed");
    }

    std::printf("\n%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
