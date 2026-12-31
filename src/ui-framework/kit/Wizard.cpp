#include "ui-framework/kit/Wizard.h"

#include <algorithm>

#include "ui-framework/kit/Buttons.h"
#include "ui-framework/kit/Icon.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/Primitives.h"

namespace ui {

namespace {
constexpr size_t kHistoryDepth = 8;

bool isContinue(const WizardPage &page, WizardEvent e) {
    const HintKey k = page.continueKey();
    if (e == WizardEvent::Confirm) return k == HintKey::A || k == HintKey::AB;
    if (e == WizardEvent::Start) return k == HintKey::Start;
    return false;
}

bool gMoved = false;   // set by a page part that moved something on Up (see wizardNoteMoved)
}  // namespace

void wizardNoteMoved() { gMoved = true; }

void WizardPage::cancel(Wizard &w) { w.cancelTo(back()); }

WizardPage *Wizard::page(PageId id) const {
    const auto it = pages_.find(id);
    return it == pages_.end() ? nullptr : it->second.get();
}

// ---------------------------------------------------------------- flow control

void Wizard::open(PageId first) {
    history_.clear();
    buttonFocused_ = false;
    WizardPage *pg = page(first);
    if (!pg) { page_ = kClosed; return; }
    page_ = first;
    pg->enter(*this);
}

void Wizard::go(PageId target) { transition(target, false, true); }
void Wizard::cancelTo(PageId target) { transition(target, true, false); }

void Wizard::transition(PageId target, bool cancelled, bool remember) {
    WizardPage *cur = current();
    if (!cur) return;
    if (target == kPrevious) {
        if (history_.empty()) target = kClose;
        else { target = history_.back(); history_.pop_back(); }
        remember = false;
    }
    WizardPage *next = target >= 0 ? page(target) : nullptr;
    if (!next) {
        page_ = kClosed;
        history_.clear();
        cur->leave(cancelled);
        return;
    }
    buttonFocused_ = false;
    // Only a page the user can return to is remembered: a Busy or Result page is never a Back target.
    if (remember && (cur->kind() == WizardPage::Kind::Step || cur->kind() == WizardPage::Kind::Capture)) {
        history_.push_back(page_);
        if (history_.size() > kHistoryDepth) history_.erase(history_.begin());
    }
    // Arriving at a page that is also the newest Back target (an explicit back to it, or Try again) makes it the
    // current page, not one to go back to: B there must not return to the same page.
    while (!history_.empty() && history_.back() == target) history_.pop_back();
    page_ = target;
    cur->leave(cancelled);
    next->enter(*this);
}

void Wizard::abort() {
    WizardPage *cur = current();
    page_ = kClosed;
    history_.clear();
    if (cur) cur->leave(true);
}

// ---------------------------------------------------------------- input

bool Wizard::handle(WizardEvent event) {
    WizardPage *pg = current();
    if (!pg) return false;
    switch (pg->kind()) {
        case WizardPage::Kind::Capture:
            pg->handle(event, *this);
            break;
        case WizardPage::Kind::Busy:
            if (event == WizardEvent::Back) { if (pg->cancellable()) pg->cancel(*this); }
            else pg->handle(event, *this);
            break;
        case WizardPage::Kind::Result:
            if (event == WizardEvent::Back) close();
            else pg->handle(event, *this);
            break;
        case WizardPage::Kind::Step: {
            if (event == WizardEvent::Back) { cancelTo(pg->back()); break; }
            Text reason;
            if (buttonFocused_) {   // the cursor is on the button in the title row: A continues, Down goes back to the page
                if (event == WizardEvent::Down) { buttonFocused_ = false; break; }
                if (event == WizardEvent::Confirm) {
                    if (pg->canContinue(reason)) pg->handle(pg->continueKey() == HintKey::Start ? WizardEvent::Start : WizardEvent::Confirm, *this);
                    break;
                }
                if (event == WizardEvent::Up || event == WizardEvent::Left || event == WizardEvent::Right ||
                    event == WizardEvent::TriggerPrev || event == WizardEvent::TriggerNext) break;
            }
            if (isContinue(*pg, event) && !pg->canContinue(reason)) break;   // swallowed; the reason line says why
            if (event == WizardEvent::Up) {
                const PageId before = page_;
                gMoved = false;
                pg->handle(event, *this);
                // Nothing moved on Up: the top of the page. The button is next, when there is one to press.
                if (page_ == before && !gMoved && showsButton(*pg) && pg->canContinue(reason)) buttonFocused_ = true;
                break;
            }
            pg->handle(event, *this);
            break;
        }
    }
    return true;
}

bool Wizard::update(float deltaSeconds) {
    WizardPage *pg = current();
    if (!pg) return false;
    const PageId before = page_;
    const bool changed = pg->update(deltaSeconds, *this);
    return changed || page_ != before;
}

bool Wizard::wantsRawInput() const {
    const WizardPage *pg = current();
    return pg && pg->kind() == WizardPage::Kind::Capture && pg->rawInput();
}

std::vector<Hint> Wizard::hints() const {
    const WizardPage *pg = current();
    if (!pg) return std::vector<Hint>();
    std::vector<Hint> own = pg->hints();
    const bool stepLike = pg->kind() == WizardPage::Kind::Step || pg->kind() == WizardPage::Kind::Capture;
    Text reason;
    if (stepLike && !pg->canContinue(reason)) {
        const HintKey key = pg->continueKey();
        own.erase(std::remove_if(own.begin(), own.end(), [key](const Hint &h) { return h.key == key; }), own.end());
    }
    if (buttonFocused_ && stepLike) {   // on the button A continues, whatever it did on the page
        const HintKey key = pg->continueKey();
        own.erase(std::remove_if(own.begin(), own.end(), [key](const Hint &h) { return h.key == key || h.key == HintKey::A; }), own.end());
        own.push_back(hint(HintKey::A, "hint.continue", true));
    }
    bool hasA = false, hasB = false;
    for (const Hint &h : own) {
        if (h.key == HintKey::A || h.key == HintKey::AB) hasA = true;
        if (h.key == HintKey::B || h.key == HintKey::AB) hasB = true;
    }
    switch (pg->kind()) {
        case WizardPage::Kind::Step: {
            if (hasB) break;
            const PageId back = pg->back();
            const bool leaves = back == kClose || (back == kPrevious && history_.empty());
            own.push_back(hint(HintKey::B, leaves ? "hint.close" : "hint.back", true));
            break;
        }
        case WizardPage::Kind::Busy:
            if (!hasB && pg->cancellable()) own.push_back(hint(HintKey::B, "hint.cancel", true));
            break;
        case WizardPage::Kind::Result:
            if (!hasA && !hasB) own.push_back(hint(HintKey::AB, "hint.done", true));
            else if (!hasB) own.push_back(hint(HintKey::B, "hint.close", true));
            break;
        case WizardPage::Kind::Capture:
            break;   // the page names everything, including its way out
    }
    return own;
}

// ---------------------------------------------------------------- drawing

Rect Wizard::panelRect(const Theme &t, const Rect &canvas, WizardFrame frame, bool fillCompact) {
    // A compact display draws its bottom bar over the canvas' last lines: the panel stays above it, with a smaller margin.
    const int margin = t.compact() ? t.px(12) : t.px(Space::margin);
    const Rect use{canvas.x, canvas.y, canvas.w, t.compact() ? std::max(0, canvas.h - t.bottomBarHeight()) : canvas.h};
    int w = t.px(1120), h = t.px(760);
    if (frame == WizardFrame::Large) { w = t.px(1812); h = t.px(860); }
    w = std::min(w, canvas.w - 2 * margin);
    h = fillCompact && t.compact() ? use.h - 2 * margin : std::min(h, use.h - 2 * margin);
    return {use.x + (use.w - w) / 2, use.y + (use.h - h) / 2, w, h};
}

int Wizard::reasonStrip(Painter &p, const Theme &t) const {
    const WizardPage *pg = current();
    if (!pg || !(pg->kind() == WizardPage::Kind::Step || pg->kind() == WizardPage::Kind::Capture) || !pg->reservesReasonStrip()) return 0;
    return p.lineHeight(FontRole::Regular, t.size(TextRole::Body)) + t.px(12);
}

Rect Wizard::bodyRect(Painter &p, const Theme &t, const Rect &canvas) const {
    const Rect panel = panelRect(t, canvas, frame_, fillCompact_);
    const int pad = t.px(Space::pad);
    const int titleH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    Rect body{panel.x + pad, panel.y + pad + titleH + t.px(Space::titleGap), panel.w - 2 * pad, 0};
    body.h = std::max(0, panel.bottom() - pad - reasonStrip(p, t) - body.y);
    return body;
}

// The button in the title row: only on a Step page (a Capture page takes raw input, a Busy or Result page has its own way on).
bool Wizard::showsButton(const WizardPage &pg) const { return pg.kind() == WizardPage::Kind::Step; }

// What the key does here, in the page's own word when its hints give one ("Install"), else Next (A) or Begin (Start).
Text Wizard::buttonLabel(const WizardPage &pg) const {
    const HintKey key = pg.continueKey();
    const std::string generic = Text::key("hint.continue").str();   // "Continue" says nothing the button's own word does not
    for (const Hint &h : pg.hints())
        if (h.key == key && !h.action.empty() && h.action.str() != generic) return h.action;
    return Text::key(key == HintKey::Start ? "wizard.proceed" : "wizard.next");
}

Rect Wizard::buttonRect(Painter &p, const Theme &t, const Rect &panel, int titleH, int progressW) const {
    const WizardPage *pg = current();
    const int pad = t.px(Space::pad);
    const TextRole role = TextRole::Body;
    const std::string label = buttonLabel(*pg).str();
    const bool start = pg->continueKey() == HintKey::Start;
    const std::string key = "(" + (start ? std::string("Start") : buttonName(t.buttonLayout(), PadButton::A)) + ")";
    const int h = titleH;
    const int icon = std::max(12, h * 55 / 100);
    const int w = t.px(12) + icon + t.px(8) + labelWidth(p, t, label, role, true) + t.px(12) + labelWidth(p, t, key, TextRole::Small, true) + t.px(20);
    const int right = panel.right() - pad - (progressW > 0 ? progressW + t.px(8) : 0);
    return {right - w, panel.y + pad, w, h};
}

void Wizard::draw(Painter &p, const Theme &t, const Rect &canvas) const {
    WizardPage *pg = current();
    if (!pg) return;
    p.fillRect(canvas, Color{0, 0, 0, uint8_t(Alpha::scrimDialog)});
    const Rect panel = panelRect(t, canvas, frame_, fillCompact_);
    const int pad = t.px(Space::pad);
    p.fillRoundedRect(panel, t.px(Radius::panel), t.palette.surfaceHi);
    if (pg->tone() != Tone::Neutral)
        p.strokeRoundedRect(panel, t.px(Radius::panel), std::max(1, t.px(Stroke::focus)), t.tone(pg->tone()));
    else if (t.borders())
        p.strokeRoundedRect(panel, t.px(Radius::panel), std::max(1, t.px(Stroke::focus)), Color::rgb(0xFFFFFF));

    // Title row: the title, and the optional "n / m" at the right (the title gives way to it).
    const int titleH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    const int inner = panel.w - 2 * pad;
    const std::string progress = pg->progress();
    int progressW = 0;
    if (!progress.empty()) {
        progressW = labelWidth(p, t, progress, TextRole::Small) + t.px(16);
        drawLabel(p, t, {panel.right() - pad - progressW + t.px(16), panel.y + pad, progressW - t.px(16), titleH}, progress,
                  TextRole::Small, TextTier::Muted, Align::Right);
    }
    int buttonW = 0;
    Text reasonNow;
    if (showsButton(*pg)) {
        // The way on, always in sight: [>] Next (A) where A continues, [check] Begin (Start) where A selects. Up from the top of the page
        // moves the cursor here, and A presses it, in both forms.
        const bool ready = pg->canContinue(reasonNow);
        const Rect r = buttonRect(p, t, panel, titleH, progressW);
        const std::string label = buttonLabel(*pg).str();
        const bool start = pg->continueKey() == HintKey::Start;
        const ButtonColors colors = readyButtonColors(t.palette);
        const bool focused = buttonFocused_ && ready;
        const Color fill = ready ? (focused ? colors.fill : Color::lerp(t.palette.surfaceHi, colors.fill, 0.35f)) : Color::lerp(t.palette.surfaceHi, Color::rgb(0xFFFFFF), 0.06f);
        const Color ink = ready ? (focused ? colors.text : t.palette.textPrimary) : t.text(TextTier::Muted);
        p.fillRoundedRect(r, r.h / 2, fill);
        if (focused) p.strokeRoundedRect(r, r.h / 2, std::max(1, t.px(Stroke::focus)), t.palette.focus);
        const int icon = std::max(12, r.h * 55 / 100);
        BootstrapIcon glyph(start ? "check-lg" : "chevron-right", icon, icon);
        glyph.drawIn(p, {r.x + t.px(12), r.y + (r.h - icon) / 2, icon, icon}, ink);
        const int lw = labelWidth(p, t, label, TextRole::Body, true);
        drawLabelColor(p, t, {r.x + t.px(12) + icon + t.px(8), r.y, lw, r.h}, label, TextRole::Body, ink, Align::Left, true);
        const std::string key = start ? std::string("Start") : buttonName(t.buttonLayout(), PadButton::A);
        const int kx = r.x + t.px(12) + icon + t.px(8) + lw + t.px(12);
        drawLabelColor(p, t, {kx, r.y, r.right() - kx - t.px(10), r.h}, "(" + key + ")", TextRole::Small, ink, Align::Left, true);
        buttonW = r.w + t.px(16);
    }
    drawLabel(p, t, {panel.x + pad, panel.y + pad, inner - progressW - buttonW, titleH}, pg->title().str(), TextRole::Heading,
              TextTier::Primary, Align::Left, true);

    const Rect body = bodyRect(p, t, canvas);
    p.pushClip(body.inset(-t.px(4)).intersect(panel));
    pg->draw(p, t, body);
    p.popClip();

    Text reason;
    if (reasonStrip(p, t) > 0 && !pg->canContinue(reason) && !reason.empty()) {
        const int line = p.lineHeight(FontRole::Regular, t.size(TextRole::Body));
        drawLabel(p, t, {body.x, panel.bottom() - pad - line, body.w, line}, reason.str(), TextRole::Body, TextTier::Muted);
    }
}

}  // namespace ui
