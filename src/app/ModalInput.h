#pragma once

#include "app/Tab.h"
#include "ui-framework/kit/Modal.h"

namespace patsgui {

// The one mapping from the shell's events to a modal dialog (ui::Modal / ui::ModalStack): the D-pad moves,
// A confirms, B backs out. Every other event returns false: a modal swallows it, tab switching included.
// Every tab and view that holds a ModalStack uses this, never its own switch. `startConfirms`: Start acts like A, as the
// quick confirm of every dialog (owner decision, 2026-12-27). Not over a list to choose from (A selects there): pass
// `!stack.topChooses()`, or use the overload that takes the stack.
inline bool toModalEvent(Event event, ui::ModalEvent &out, bool startConfirms = true) {
    switch (event) {
        case Event::Up:      out = ui::ModalEvent::Up; return true;
        case Event::Down:    out = ui::ModalEvent::Down; return true;
        case Event::Left:    out = ui::ModalEvent::Left; return true;
        case Event::Right:   out = ui::ModalEvent::Right; return true;
        case Event::Confirm: out = ui::ModalEvent::Confirm; return true;
        case Event::Back:    out = ui::ModalEvent::Back; return true;
        case Event::Start:
            if (!startConfirms) return false;
            out = ui::ModalEvent::Confirm;
            return true;
        default: return false;
    }
}

inline bool toModalEvent(Event event, ui::ModalEvent &out, const ui::ModalStack &stack) { return toModalEvent(event, out, !stack.topChooses()); }

}  // namespace patsgui
