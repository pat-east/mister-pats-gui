#pragma once

#include <string>

// What the game list can show about a game that the file name does not say: developer, publisher, genre, release year, the
// number of players and the community rating. Empty means unknown; nothing is invented. Facts come from the libretro database
// (LibretroMetadata) and from LaunchBox (LaunchBoxMetadata); the rating only from LaunchBox.
struct GameMeta {
    std::string developer, publisher, genre, year, players;
    std::string rating;        // average of 1 to 5 stars, "4.69"; empty = none
    std::string ratingVotes;   // how many votes it is the average of, "1036"
    bool empty() const {
        return developer.empty() && publisher.empty() && genre.empty() && year.empty() && players.empty() && rating.empty();
    }
};
