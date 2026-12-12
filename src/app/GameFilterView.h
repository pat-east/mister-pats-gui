#pragma once

// "Filter games": the dialog of the Games tab that narrows the list by what the libretro game info says (genre, players,
// decade, developer, publisher). One page, two columns:
//
//   left   the five filters, each with its value ("Any" until one is chosen);
//   right  the values of the filter that has the cursor, with the number of games each one has;
//   below  how many games the list has now, live.
//
// Up/Down move in the column that has the focus, Right goes to the values, Left back to the filters (A on a filter goes to its
// values too). A on a value sets it, A on the value that is set clears it, "Any" clears it as well; the list behind the dialog
// follows at once. LT/RT jump to the next letter in a long list (developers, publishers). Y clears every filter. B or Start closes.
//
//   GameFilterView filter_{library_};                         // member
//   filter_.open(system_);                                    // X on the search field
//   // handle(): if (filter_.isOpen()) { if (filter_.handle(event)) /* the list changed */; return true; }
//   // hints():  if (filter_.isOpen()) return filter_.hints();   draw(): filter_.draw(p, t, p.bounds());

#include <string>
#include <vector>

#include "app/Library.h"
#include "app/Tab.h"
#include "ui-framework/kit/List.h"

namespace patsgui {

class GameFilterView {
public:
    explicit GameFilterView(Library &library) : library_(library) {}

    // `system`: the games the count below the columns is about (empty: all games).
    void open(const SystemId &system);
    bool isOpen() const { return open_; }
    void close() { open_ = false; }

    // Routes one event while open (it takes every event). True when the filter changed.
    bool handle(Event event);
    std::vector<ui::Hint> hints() const;
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas);

    // What a value is called on screen ("One player" for players "1"; "Any" for an empty one).
    static std::string valueLabel(FilterField field, const std::string &value);
    // "Platform, 1990s": the values that are set, for the list's header; empty without a filter.
    static std::string summary(const GameFilter &filter);

    static void registerStrings(ui::Catalog &c);

private:
    static constexpr int kFields = 6;
    static const FilterField kOrder[kFields];

    const std::vector<FilterChoice> &choices(int field);
    int valueCount(int field) { return int(choices(field).size()) + 1; }   // "Any" first
    int currentValueRow(int field);
    void focusField(int field);
    void forgetCounts();
    bool setValue(int field, int row);
    bool clearAll();
    void jumpLetter(int direction);

    Library &library_;
    bool open_ = false;
    SystemId system_;
    int column_ = 0;                     // 0 the filters, 1 the values
    int field_ = 0;                      // the filter that has the cursor
    int valueRow_ = 0;                   // the cursor in the values (0 = Any)
    std::vector<FilterChoice> cache_[kFields];
    bool have_[kFields] = {false, false, false, false, false, false};
    ui::ListLayout fieldList_, valueList_;
};

}  // namespace patsgui
