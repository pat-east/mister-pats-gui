#pragma once

#include <string>

// The presentations of a game list that are saved in the preferences (and used by the new GUI's views).
enum class GameView { List, Grid, BoxartSmall, Sliding, kCount };

// The stable, lowercase names used in preferences.txt ("list", "small", "grid", "sliding").
inline GameView gameViewFromName(const std::string &name) {
    if (name == "list") return GameView::List;
    if (name == "small") return GameView::BoxartSmall;
    if (name == "sliding") return GameView::Sliding;
    return GameView::Grid;
}

inline const char *nameForGameView(GameView view) {
    switch (view) {
    case GameView::List: return "list";
    case GameView::BoxartSmall: return "small";
    case GameView::Sliding: return "sliding";
    case GameView::Grid:
    default: return "grid";
    }
}

// The label shown for a presentation.
inline const char *displayNameForGameView(GameView view) {
    switch (view) {
    case GameView::Grid: return "Grid";
    case GameView::BoxartSmall: return "Boxart small";
    case GameView::Sliding: return "Sliding";
    case GameView::List:
    default: return "List";
    }
}
