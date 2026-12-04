#include "screen.h"

#include "epd_panel.h"
#include "power.h"

namespace {

// After this many quick (partial) updates, the next change to a calm screen
// is done as a clean (full, flashing) redraw to wipe away the ghosts.
const int kPartialsBeforeClean = 25;

// If the picture comes out sideways or upside down on the real board, change
// this: 0, 1, 2 or 3 turns it a quarter turn at a time.
const uint8_t kRotation = 0;

ScreenModel g_wanted;         // what loop() has asked for
bool g_dirty = false;         // g_wanted has not been drawn yet
bool g_cleanRequested = false;
volatile bool g_busy = false; // the task is drawing right now
volatile bool g_ready = false;
int g_partials = 0;

portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t g_task = nullptr;
GFXcanvas1* g_canvas = nullptr;

void copyText(char* to, size_t size, const char* from) {
    strncpy(to, from ? from : "", size - 1);
    to[size - 1] = '\0';
}

bool calmFace(Face face) { return face == Face::Idle || face == Face::Asleep || face == Face::Off; }

void screenTask(void*) {
    for (;;) {
        // Sleep until loop() changes something (or check twice a second anyway).
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));

        ScreenModel model;
        bool work, clean;
        portENTER_CRITICAL(&g_lock);
        work = g_dirty || g_cleanRequested;
        clean = g_cleanRequested;
        model = g_wanted;
        g_dirty = false;
        g_cleanRequested = false;
        if (work) g_busy = true;
        portEXIT_CRITICAL(&g_lock);
        if (!work) continue;

        screen_draw::draw(*g_canvas, model);

        if (g_partials >= kPartialsBeforeClean && calmFace(model.face)) clean = true;
        bool ok;
        if (clean) {
            ok = epd::fullRefresh(g_canvas->getBuffer());
            g_partials = 0;
        } else {
            ok = epd::partialRefresh(g_canvas->getBuffer());
            g_partials++;
        }
        if (!ok) Serial.println("screen: no answer from the e-paper panel");

        g_busy = false;
    }
}

void changed() {
    if (g_task != nullptr) xTaskNotifyGive(g_task);
}

}  // namespace

namespace screen {

bool begin() {
    g_canvas = new GFXcanvas1(epd::kWidth, epd::kHeight);
    if (g_canvas == nullptr || g_canvas->getBuffer() == nullptr) return false;
    g_canvas->setRotation(kRotation);
    epd::begin();
    g_ready = true;
    // The first picture after power-up is always a clean (full) redraw.
    xTaskCreatePinnedToCore(screenTask, "screen", 8192, nullptr, 2, &g_task, 1);
    return g_task != nullptr;
}

void show(Face face, const char* title, const char* line1, const char* line2) {
    if (!g_ready) return;
    ScreenModel next;
    portENTER_CRITICAL(&g_lock);
    next = g_wanted;
    portEXIT_CRITICAL(&g_lock);

    // A new kind of screen drops the level bar; the self-test puts it back.
    if (next.face != face) next.bar = -1;
    next.face = face;
    copyText(next.title, sizeof(next.title), title);
    copyText(next.line1, sizeof(next.line1), line1);
    copyText(next.line2, sizeof(next.line2), line2);

    portENTER_CRITICAL(&g_lock);
    bool differs = !screen_draw::sameScreen(next, g_wanted);
    if (differs) {
        g_wanted = next;
        g_dirty = true;
    }
    portEXIT_CRITICAL(&g_lock);
    if (differs) changed();
}

void status(const char* text) {
    if (!g_ready) return;
    portENTER_CRITICAL(&g_lock);
    bool differs = strncmp(g_wanted.status, text, sizeof(g_wanted.status) - 1) != 0;
    if (differs) {
        copyText(g_wanted.status, sizeof(g_wanted.status), text);
        g_dirty = true;
    }
    portEXIT_CRITICAL(&g_lock);
    if (differs) changed();
}

void levelBar(int percent) {
    if (!g_ready) return;
    if (percent > 100) percent = 100;
    if (percent >= 0) percent = (percent + 5) / 10 * 10;  // steps of ten: fewer redraws
    portENTER_CRITICAL(&g_lock);
    bool differs = g_wanted.bar != percent;
    if (differs) {
        g_wanted.bar = percent;
        g_dirty = true;
    }
    portEXIT_CRITICAL(&g_lock);
    if (differs) changed();
}

bool waitUntilShown(uint32_t timeoutMs) {
    if (!g_ready) return false;
    uint32_t start = millis();
    for (;;) {
        portENTER_CRITICAL(&g_lock);
        bool pending = g_dirty || g_cleanRequested;
        portEXIT_CRITICAL(&g_lock);
        if (!pending && !g_busy) return true;
        if (millis() - start > timeoutMs) return false;
        delay(10);
    }
}

void powerDown() {
    if (!g_ready) return;
    // One clean redraw of whatever was asked for last, so the picture that
    // stays on the glass for hours has no ghosts.
    portENTER_CRITICAL(&g_lock);
    g_cleanRequested = true;
    portEXIT_CRITICAL(&g_lock);
    changed();
    delay(20);
    waitUntilShown();
    g_ready = false;  // nothing more is drawn until the next start-up
    epd::sleep();
    power::screenSupply(false);
}

}  // namespace screen
