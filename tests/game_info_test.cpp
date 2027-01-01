// Host-side checks for what is stored about a game besides its pictures (src/device/GameInfoStore.h):
// the two sources are kept apart, ScreenScraper comes first, and ScreenScraper's answer is read as the screen needs it.
//
// Build and run:  make -f tests/Makefile

#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "../src/device/GameFacts.h"
#include "../src/device/GameInfoStore.h"
#include "../src/device/SourceOrder.h"
#include "../src/device/MiniJson.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

}  // namespace

int main() {
    char templ[] = "/tmp/game_info_XXXXXX";
    if (!mkdtemp(templ)) return 1;
    const std::string dir = templ;
    const std::string key = "SNES|Super Metroid";

    using namespace GameInfoStore;
    Info out;
    long long at = 0;
    check(!load(dir, key, Source::ScreenScraper, out, &at), "nothing is stored for a game nobody asked about");

    Info tgdb;
    tgdb.overview = "From TheGamesDB.\nTwo lines, with a \\ in it.";
    tgdb.players = "1";
    tgdb.year = "1994";
    check(save(dir, key, Source::TheGamesDB, tgdb, 1000), "a part is saved");
    check(load(dir, key, Source::TheGamesDB, out, &at) && out.overview == tgdb.overview && out.players == "1" && at == 1000,
          "it comes back as it was, with line breaks and backslashes");
    check(!load(dir, key, Source::ScreenScraper, out), "the other source has no part yet");

    Info ss;
    ss.overview = "From ScreenScraper.";
    ss.developer = "Nintendo";
    check(save(dir, key, Source::ScreenScraper, ss, 2000), "the other source saves its part");
    check(load(dir, key, Source::TheGamesDB, out, &at) && out.overview == tgdb.overview && at == 1000,
          "the first part is untouched by it");
    Info asked;   // "asked, nothing known" is a part as well
    check(save(dir, key, Source::ScreenScraper, asked, 3000) && load(dir, key, Source::ScreenScraper, out, &at) && out.empty() && at == 3000,
          "an answer without data is stored as asked");

    Info referred = ss;
    referred.reference = "120704";
    check(save(dir, key, Source::ScreenScraper, referred, 3500) && load(dir, key, Source::ScreenScraper, out) && out.reference == "120704" &&
              save(dir, key, Source::ScreenScraper, ss, 3600) && load(dir, key, Source::ScreenScraper, out) && out.reference.empty(),
          "the part says when it is of the game the user named");
    check(save(dir, key, Source::ScreenScraper, ss, 4000), "ScreenScraper's part again");
    Info a, b;
    load(dir, key, Source::ScreenScraper, a);
    load(dir, key, Source::TheGamesDB, b);
    const Info both = merged(a, b);
    check(both.overview == "From ScreenScraper." && both.developer == "Nintendo" && both.players == "1" && both.year == "1994",
          "merged: ScreenScraper first, TheGamesDB where it has nothing");

    const std::string json = R"({"synopsis":[{"langue":"fr","text":"Un jeu."},{"langue":"en","text":"A game."}],
        "developpeur":{"id":"1","text":"Nintendo R&D1"},"editeur":{"text":"Nintendo"},"joueurs":{"text":"1-2"},"note":{"text":"15"},
        "genres":[{"noms":[{"langue":"fr","text":"Plateforme"},{"langue":"en","text":"Platform"}]},{"noms":[{"langue":"en","text":"Action"}]},
                  {"noms":[{"langue":"en","text":"Platform"}]},{"noms":[{"langue":"en","text":"Sci-fi"}]}],
        "dates":[{"region":"jp","text":"1994-03-19"},{"region":"wor","text":"1994-04-18"},{"region":"eu","text":"1994-07-17"}]})";
    JsonValue game;
    std::string error;
    check(parseJson(json, game, error), "a sample answer parses");
    const Info info = fromScreenScraper(game, "eu");
    check(info.overview == "A game.", "the description is read in English");
    check(info.developer == "Nintendo R&D1" && info.publisher == "Nintendo" && info.players == "1-2", "developer, publisher and players");
    check(info.genre == "Platform, Action", "the first two different genres");
    check(info.rating == "3.8", "15 of 20 is 3.8 stars");
    check(info.year == "1994", "the year of the preferred region");

    check(plainText("He said &quot;go&quot; &amp; left. It&#039;s &lt;ok&gt;.") == "He said \"go\" & left. It's <ok>.", "character references are the characters");
    check(plainText("One<br />Two<br>Three<p>Four") == "One\nTwo\nThree\nFour", "line breaks come from <br> and <p>, other tags go");
    check(plainText("caf&#233; &#x2014; fine &unknown; &") == "caf\xC3\xA9 \xE2\x80\x94 fine &unknown; &", "numeric references become UTF-8; unknown ones stay");
    Info rough;
    rough.overview = "A &quot;game&quot;.";
    save(dir, "X|Rough", Source::TheGamesDB, rough, 1);
    check(load(dir, "X|Rough", Source::TheGamesDB, out) && out.overview == "A \"game\".", "an entry stored with references reads back plain");
    check(clipOverview("Short.") == "Short.", "a short description is kept as it is");
    std::string longText;
    for (int i = 0; i < 40; ++i) longText += "This is one sentence of the description. ";
    const std::string clipped = clipOverview(longText);
    check(clipped.size() <= 1200 && clipped.back() == '.' && clipped.find("...") == std::string::npos, "a long one is cut after a sentence");
    const std::string noStops = clipOverview(std::string(300, 'a') + " " + std::string(1200, 'b'));
    check(noStops.size() <= 1203 && noStops.compare(noStops.size() - 3, 3, "...") == 0, "one without sentences is cut at a word, with dots");

    JsonValue none;
    parseJson("{}", none, error);
    check(fromScreenScraper(none, "eu").empty(), "an answer without information gives nothing");

    // The user's order of the sources (SourceOrder.h).
    {
        using sources::Kind;
        const auto text = [](Kind kind) {
            std::string out;
            for (const std::string &s : sources::order(kind)) out += s + " ";
            return out;
        };
        sources::reset();
        check(text(Kind::Title) == "file launchbox screenscraper thegamesdb " && sources::isDefault(Kind::Facts), "the file name is the first title by default");
        sources::set(Kind::Boxart, {{"launchbox"}, {"thegamesdb"}, {"libretro", false}});
        check(text(Kind::Boxart) == "thegamesdb screenscraper ", "what delivers nothing is dropped, what is new follows, off is not asked");
        const auto kept = sources::withShown(sources::complete(Kind::Facts, {}), {{"launchbox"}, {"libretro"}});
        check(kept[0].source == "launchbox" && kept[1].source == "libretro" && kept[2].source == "screenscraper",
              "a source that is not listed keeps its place");
        Info ss, tgdb;
        ss.overview = "SS";
        tgdb.overview = "TGDB";
        check(merged(ss, tgdb).overview == "SS", "the description of ScreenScraper comes first by default");
        sources::set(Kind::Description, {{"thegamesdb"}});
        check(merged(ss, tgdb).overview == "TGDB", "the user's order decides");
        sources::set(Kind::Description, {{"thegamesdb", false}, {"screenscraper", false}});
        check(merged(ss, tgdb).overview.empty() && sources::order(Kind::Description).empty(), "with every source off there is no description");
        GameMeta a, b, out;
        a.year = "1990";
        b.year = "1991";
        b.rating = "4.0";
        b.ratingVotes = "100";
        gamefacts::Answers answers;
        answers.libretro = &a;
        answers.launchBox = &b;
        sources::reset();
        check(gamefacts::resolve(answers, out) && out.year == "1990" && out.rating == "4.0", "facts: libretro first, the rating from LaunchBox");
        sources::set(Kind::Facts, {{"launchbox"}});
        check(gamefacts::resolve(answers, out) && out.year == "1991", "facts: the other way round");
        sources::reset();
    }

    std::system(("rm -rf '" + dir + "'").c_str());
    std::printf("\n%s\n", failures ? "FAILURES" : "all checks passed");
    return failures ? 1 : 0;
}
