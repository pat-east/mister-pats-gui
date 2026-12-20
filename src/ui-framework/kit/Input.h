#pragma once

#include <string>
#include <vector>

#include "ui-framework/kit/Components.h"

namespace ui {

// The text color with the better contrast on a given background (dark or white).
Color contrastText(const Color &background);

// The fill and label color of a focused, ready button: the usual white label on the accent, with the accent
// darkened as far as needed for 4.5 : 1; where white cannot get there (a light accent, a bright high-contrast
// highlight) a dark label on the accent itself.
struct ButtonColors { Color fill; Color text; };
ButtonColors readyButtonColors(const Palette &palette);

// ---- ActionButton: the large focusable action inside a screen (docs/components/ActionButton.md). Not a
//      dialog button: dialogs have none. Ready = can run; Idle = not focused and not running; Unavailable =
//      cannot run yet (it says why in its label).
enum class ButtonState { Ready, Unavailable };
// Optional extras: `sublabel` is a second, smaller line under the label (what the action will use, e.g. the ROM version a game starts with); `chevrons`
// draws a chevron at each end of the button, naming that Left and Right step something on it (the same value the sublabel shows).
struct ActionButtonExtra {
    std::string sublabel;
    bool chevrons = false;
    std::string icon;   // a Bootstrap icon name: with it the button is a split button, the icon on a block at the left (see drawActionButton)
    std::string value;  // split button: a short value right-aligned in the accent text color, before the chevrons and the key ("1 / 7")
    bool secondary = false;   // split button: the block stays a quiet tint of the accent, also with the cursor, so a main button next to it stays the main one
};
void drawActionButton(Painter &p, const Theme &t, const Rect &r, const std::string &label, ButtonState state, bool focused);
void drawActionButton(Painter &p, const Theme &t, const Rect &r, const std::string &label, ButtonState state, bool focused, const ActionButtonExtra &extra);

// ---- TextField: one line of text (docs/components/TextField.md). The hint about the keys is not inside
//      the field; the help bar names them.
struct TextFieldSpec {
    Text placeholder;
    std::string value;
    bool masked = false;      // shows one * per character
    bool focused = false;     // the cursor is on the field: a focus outline
    bool editing = false;     // the keyboard is open: a text cursor after the value
};
void drawTextField(Painter &p, const Theme &t, const Rect &r, const TextFieldSpec &spec);

// ---- Keyboard: the on-screen keyboard (docs/components/Keyboard.md). A ported copy of Classic's
//      OnScreenKeyboard: 16 units wide, five rows, a number pad on the right, append-only text.
enum class KeyResult { None, Changed, Submitted };

class Keyboard {
public:
    explicit Keyboard(size_t maxLength = 64) : maxLength_(maxLength) {}
    ~Keyboard();

    void setValue(const std::string &value) { value_ = value.substr(0, maxLength_); }
    const std::string &value() const { return value_; }
    void setMaxLength(size_t maxLength) { maxLength_ = maxLength; }
    // A masked keyboard shows the Show / Hide key; masked() is whether the text is hidden right now.
    void setMasked(bool masked) { masked_ = masked; revealEnabled_ = masked; }
    bool masked() const { return masked_; }
    // The number pad only (a PIN): 7 8 9 / 4 5 6 / 1 2 3 / Delete 0 Done, centered, with larger keys. No letters, symbols, space or reveal.
    void setNumeric(bool numeric);
    bool numeric() const { return numeric_; }
    void clear();                    // wipes the text

    void move(int dx, int dy);       // the D-pad
    KeyResult press();               // the focused key (A)
    KeyResult backspace();           // the Delete shortcut (X)
    KeyResult space();               // the Space shortcut (Y)
    // A character from a physical keyboard: appended like the on-screen key would (the length limit applies; the number pad takes
    // digits only; anything that is not printable ASCII does nothing).
    KeyResult type(char c);

    // The panel's height, and drawing it into `area` (the panel is as wide as `area` allows, centered).
    // `maxHeight` > 0: when the natural height does not fit (a 240 line screen), the keys get lower, down to a floor, so every row stays reachable (the letter keys keep most of their height: their labels need it).
    int height(const Theme &t, int maxHeight = 0) const;
    void draw(Painter &p, const Theme &t, const Rect &area) const;

private:
    enum class Kind { Character, Shift, Symbols, Space, Backspace, Clear, Reveal, Done };
    struct Key {
        Kind kind = Kind::Character;
        char character = 0;
        const char *label = nullptr;   // catalog key of an action key
        int row = 0, column = 0, units = 1;
    };
    std::vector<Key> keys() const;
    KeyResult erase();

    std::string value_;
    size_t maxLength_;
    int cursor_ = 0;                 // an index into keys()
    bool uppercase_ = false;         // Shift stays on until pressed again
    bool symbols_ = false;
    bool masked_ = false;
    bool revealEnabled_ = false;
    bool numeric_ = false;
};

}  // namespace ui
