#include "screen_draw.h"

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <string.h>

namespace {

using screen_draw::kBlack;
using screen_draw::kWhite;

const int kW = 200;

// ---------------------------------------------------------------- text

int textWidth(Adafruit_GFX& g, const char* text) {
    int16_t x, y;
    uint16_t w, h;
    g.getTextBounds(text, 0, 0, &x, &y, &w, &h);
    return w;
}

// Print `text` centred, with its baseline at `y`.  If it is too wide for the
// wanted font it steps down to a smaller one.
void centred(Adafruit_GFX& g, const char* text, int y, const GFXfont* font) {
    if (text[0] == '\0') return;
    const GFXfont* choices[] = {font, &FreeSans9pt7b, nullptr /* the small built-in font */};
    g.setTextColor(kBlack);
    g.setTextSize(1);
    for (const GFXfont* f : choices) {
        g.setFont(f);
        int width = textWidth(g, text);
        if (width > kW - 4 && f != nullptr) continue;  // too wide: try the next size down
        int x = (kW - width) / 2;
        // The built-in font is placed by its top edge, the others by their baseline.
        g.setCursor(x < 0 ? 0 : x, f == nullptr ? y - 7 : y);
        g.print(text);
        return;
    }
}

// ---------------------------------------------------------------- face
//
// A rounded head with two eyes and a mouth.  Everything is thick, simple
// shapes: e-paper shows those crisply and they survive ghosting.

const int kHeadX = 44, kHeadY = 6, kHeadW = 112, kHeadH = 78;
const int kEyeY = 36, kEyeLeftX = 78, kEyeRightX = 122;
const int kMouthX = 100, kMouthY = 60;

void thickLine(Adafruit_GFX& g, int x0, int y0, int x1, int y1) {
    for (int d = -1; d <= 1; d++) {
        g.drawLine(x0, y0 + d, x1, y1 + d, kBlack);
        g.drawLine(x0 + d, y0, x1 + d, y1, kBlack);
    }
}

// Half a ring, three pixels thick.  top = true gives an arch (a frown or a
// closed happy eye), false gives a bowl (a smile).  Drawn as a black disc
// with a white middle, then the unwanted half painted out.
void halfRing(Adafruit_GFX& g, int cx, int cy, int r, bool top) {
    g.fillCircle(cx, cy, r, kBlack);
    g.fillCircle(cx, cy, r - 3, kWhite);
    if (top) g.fillRect(cx - r, cy + 1, 2 * r + 1, r, kWhite);
    else g.fillRect(cx - r, cy - r, 2 * r + 1, r, kWhite);
}

void eyeOpen(Adafruit_GFX& g, int x, int r) { g.fillCircle(x, kEyeY, r, kBlack); }
void eyeRing(Adafruit_GFX& g, int x) {
    g.fillCircle(x, kEyeY, 8, kBlack);
    g.fillCircle(x, kEyeY, 5, kWhite);
}
void eyeHappy(Adafruit_GFX& g, int x) { halfRing(g, x, kEyeY + 4, 9, true); }
void eyeShut(Adafruit_GFX& g, int x) { thickLine(g, x - 8, kEyeY + 2, x + 8, kEyeY + 2); }
void eyeCross(Adafruit_GFX& g, int x) {
    thickLine(g, x - 6, kEyeY - 6, x + 6, kEyeY + 6);
    thickLine(g, x - 6, kEyeY + 6, x + 6, kEyeY - 6);
}

void bothEyes(Adafruit_GFX& g, void (*eye)(Adafruit_GFX&, int)) {
    eye(g, kEyeLeftX);
    eye(g, kEyeRightX);
}

void mouthSmile(Adafruit_GFX& g, int r) { halfRing(g, kMouthX, kMouthY - r / 2, r, false); }
void mouthFrown(Adafruit_GFX& g) { halfRing(g, kMouthX, kMouthY + 8, 11, true); }  // must stay clear of the chin
void mouthFlat(Adafruit_GFX& g, int halfWidth) { thickLine(g, kMouthX - halfWidth, kMouthY + 2, kMouthX + halfWidth, kMouthY + 2); }
void mouthOpen(Adafruit_GFX& g, int r) {
    g.fillCircle(kMouthX, kMouthY + 2, r, kBlack);
    if (r > 5) g.fillCircle(kMouthX, kMouthY + 2, r - 3, kWhite);
}

// A small label beside the head: "!", "?", "z z".
void sideNote(Adafruit_GFX& g, const char* text) {
    g.setFont(&FreeSansBold12pt7b);
    g.setTextColor(kBlack);
    g.setCursor(kHeadX + kHeadW + 8, kHeadY + 24);
    g.print(text);
}

void drawFace(Adafruit_GFX& g, Face face) {
    // Head: a thick rounded outline.
    for (int d = 0; d < 3; d++) {
        g.drawRoundRect(kHeadX + d, kHeadY + d, kHeadW - 2 * d, kHeadH - 2 * d, 18 - d, kBlack);
    }

    switch (face) {
        case Face::Idle:
            mouthSmile(g, 10);
            eyeOpen(g, kEyeLeftX, 6);
            eyeOpen(g, kEyeRightX, 6);
            break;
        case Face::TodoListening:
            eyeOpen(g, kEyeLeftX, 8);
            eyeOpen(g, kEyeRightX, 8);
            mouthOpen(g, 5);
            break;
        case Face::LongRecording:
            eyeOpen(g, kEyeLeftX, 8);
            eyeOpen(g, kEyeRightX, 8);
            mouthOpen(g, 5);
            g.fillCircle(kHeadX - 16, kHeadY + 14, 7, kBlack);  // the "recording" dot
            break;
        case Face::Syncing:
            bothEyes(g, eyeRing);
            mouthFlat(g, 10);
            break;
        case Face::AllSynced:
            mouthSmile(g, 16);  // mouth first: its arc paints out a box above it
            bothEyes(g, eyeHappy);
            break;
        case Face::Error:
            mouthFrown(g);
            bothEyes(g, eyeCross);
            break;
        case Face::Reminder:
            eyeOpen(g, kEyeLeftX, 8);
            eyeOpen(g, kEyeRightX, 8);
            mouthOpen(g, 8);
            sideNote(g, "!");
            break;
        case Face::NoCard:
            bothEyes(g, eyeRing);
            mouthFlat(g, 14);
            sideNote(g, "?");
            break;
        case Face::Asleep:
            bothEyes(g, eyeShut);
            mouthFlat(g, 5);
            sideNote(g, "z z");
            break;
        case Face::Off:
            bothEyes(g, eyeShut);
            mouthFlat(g, 5);
            break;
    }
}

}  // namespace

namespace screen_draw {

void draw(Adafruit_GFX& g, const ScreenModel& m) {
    g.fillScreen(kWhite);
    g.setTextWrap(false);

    drawFace(g, m.face);

    centred(g, m.title, 112, &FreeSansBold12pt7b);
    centred(g, m.line1, 136, &FreeSans9pt7b);
    centred(g, m.line2, 157, &FreeSans9pt7b);

    if (m.bar >= 0) {
        int percent = m.bar > 100 ? 100 : m.bar;
        g.drawRect(20, 164, 160, 9, kBlack);
        g.fillRect(20, 164, percent * 160 / 100, 9, kBlack);
    }

    if (m.status[0] != '\0') {
        g.drawFastHLine(10, 177, kW - 20, kBlack);
        centred(g, m.status, 194, &FreeSans9pt7b);
    }
    g.setFont(nullptr);
}

bool sameScreen(const ScreenModel& a, const ScreenModel& b) {
    return a.face == b.face && a.bar == b.bar && strcmp(a.title, b.title) == 0 && strcmp(a.line1, b.line1) == 0 &&
           strcmp(a.line2, b.line2) == 0 && strcmp(a.status, b.status) == 0;
}

}  // namespace screen_draw
