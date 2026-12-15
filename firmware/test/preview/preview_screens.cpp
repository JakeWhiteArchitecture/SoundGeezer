// Draws every SoundGeezer screen on this computer and saves each one as a
// picture, using the same drawing code the device runs (src/screen_draw.cpp).
// Run it with:  sh firmware/preview_screens.sh
#include <stdio.h>

#include <Adafruit_GFX.h>

#include "screen_draw.h"

struct Shot {
    const char* file;
    ScreenModel model;
};

static ScreenModel make(Face face, const char* title, const char* line1, const char* line2, const char* status,
                        int bar = -1) {
    ScreenModel m;
    m.face = face;
    snprintf(m.title, sizeof(m.title), "%s", title);
    snprintf(m.line1, sizeof(m.line1), "%s", line1);
    snprintf(m.line2, sizeof(m.line2), "%s", line2);
    snprintf(m.status, sizeof(m.status), "%s", status);
    m.bar = bar;
    return m;
}

int main(int argc, char** argv) {
    const char* folder = argc > 1 ? argv[1] : ".";
    const char* status = "80%   3 to send   14:32";
    const Shot shots[] = {
        {"01_idle", make(Face::Idle, "SoundGeezer", "hold BOOT: to-do", "PWR: record  x2: sync", status)},
        {"02_todo", make(Face::TodoListening, "listening", "let go to stop", "", status)},
        {"03_recording", make(Face::LongRecording, "recording", "12 min", "PWR to stop", status)},
        {"04_saved", make(Face::AllSynced, "saved", "to-do, 4 s", "", "80%   4 to send   14:32")},
        {"05_syncing", make(Face::Syncing, "syncing", "2 of 3", "MEET_20261204_101500", status)},
        {"06_synced", make(Face::AllSynced, "all synced", "3 confirmed", "", "80%   0 to send   14:33")},
        {"07_sync_failed", make(Face::Error, "sync needed", "no Wi-Fi found", "", status)},
        {"08_reminder", make(Face::Reminder, "Call the surveyor", "2 hours overdue", "Example House", status)},
        {"09_no_card", make(Face::NoCard, "no card", "[BOOT]   pwr", "speak: bar moves", "80%   --:--", 60)},
        {"09b_card_wrong_format", make(Face::NoCard, "card not FAT32", "format it as FAT32", "on a computer", "80%   --:--")},
        {"10_asleep", make(Face::Asleep, "asleep", "hold BOOT: to-do", "next sync 00:00", "80%   3 to send")},
        {"11_off", make(Face::Off, "off", "hold PWR to start", "", "")},
    };

    for (const Shot& shot : shots) {
        GFXcanvas1 canvas(200, 200);
        screen_draw::draw(canvas, shot.model);

        char path[256];
        snprintf(path, sizeof(path), "%s/%s.pbm", folder, shot.file);
        FILE* out = fopen(path, "wb");
        if (!out) {
            perror(path);
            return 1;
        }
        // PBM wants 1 = black; the canvas (like the e-paper) uses 1 = white.
        fprintf(out, "P4\n200 200\n");
        const uint8_t* pixels = canvas.getBuffer();
        for (int i = 0; i < 5000; i++) fputc(static_cast<uint8_t>(~pixels[i]), out);
        fclose(out);
        printf("wrote %s\n", path);
    }
    return 0;
}
