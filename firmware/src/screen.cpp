#include "screen.h"

#include <Arduino_GFX_Library.h>

#include "pins.h"

namespace {

// Colours in the screen's 16-bit format.
const uint16_t kBackground = 0x0841;  // very dark grey
const uint16_t kTeal = 0x5E54;        // #5DCAA5  the SoundGeezer face colour
const uint16_t kTealLight = 0x9F19;   // #9FE1CB
const uint16_t kAmber = 0xFD20;
const uint16_t kRed = 0xF800;
const uint16_t kGreen = 0x07E0;
const uint16_t kGrey = 0x8410;

// The same wiring as Waveshare's "04_gfx_helloworld" demo.
Arduino_DataBus* g_bus = new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_MOSI, GFX_NOT_DEFINED);
Arduino_GFX* g_gfx = new Arduino_ST7789(g_bus, PIN_LCD_RST, 0 /* rotation */, true /* IPS */, 240, 240);

bool g_ready = false;
String g_shown;        // what is on screen now, to avoid needless redraws
String g_statusShown;
int g_barShown = -1;

uint16_t colourFor(Face face) {
    switch (face) {
        case Face::TodoListening:
        case Face::LongRecording: return kRed;
        case Face::AllSynced: return kGreen;
        case Face::Error:
        case Face::Reminder:
        case Face::NoCard: return kAmber;
        case Face::Syncing: return kTealLight;
        default: return kTeal;
    }
}

void centred(const char* text, int y, uint8_t size, uint16_t colour) {
    g_gfx->setTextSize(size);
    g_gfx->setTextColor(colour, kBackground);
    int width = strlen(text) * 6 * size;  // the built-in font is 6 pixels wide
    g_gfx->setCursor(max(0, (240 - width) / 2), y);
    g_gfx->print(text);
}

}  // namespace

namespace screen {

bool begin() {
    pinMode(PIN_LCD_BACKLIGHT, OUTPUT);
    if (!g_gfx->begin()) return false;
    g_gfx->setTextWrap(false);
    g_gfx->fillScreen(kBackground);
    backlight(true);
    g_ready = true;
    return true;
}

void backlight(bool on) { digitalWrite(PIN_LCD_BACKLIGHT, on ? HIGH : LOW); }

void show(Face face, const char* title, const char* line1, const char* line2) {
    if (!g_ready) return;
    String wanted = String(static_cast<int>(face)) + "|" + title + "|" + line1 + "|" + line2;
    if (wanted == g_shown) return;
    g_shown = wanted;

    // PHASE 2: draw the face here instead of the coloured band.
    g_gfx->fillRect(0, 0, 240, 206, kBackground);
    g_gfx->fillRoundRect(20, 16, 200, 10, 5, colourFor(face));
    centred(title, 60, strlen(title) > 12 ? 2 : 3, colourFor(face));
    centred(line1, 120, 2, kTealLight);
    centred(line2, 156, 2, kGrey);
    g_barShown = -1;
}

void status(const char* text) {
    if (!g_ready || g_statusShown == text) return;
    g_statusShown = text;
    g_gfx->fillRect(0, 216, 240, 24, kBackground);
    centred(text, 222, 1, kGrey);
}

void levelBar(int percent) {
    if (!g_ready) return;
    percent = constrain(percent, 0, 100);
    if (percent == g_barShown) return;
    g_barShown = percent;
    g_gfx->fillRect(20, 190, 200, 10, kGrey);
    g_gfx->fillRect(20, 190, percent * 2, 10, kTeal);
}

}  // namespace screen
