// SoundGeezer firmware - the main program.
// For the Waveshare ESP32-S3-ePaper-1.54 (V2).
//
// PHASE 1 (this file): record to-dos and long recordings to the SD card, sync
// them to the server, simple faces on the e-paper screen, over-the-air
// updates, and a self-test screen when there is no SD card.
//
// PHASE 2 hooks already here: scheduled sync with deep sleep (switch on with
// SG_DEEP_SLEEP below) and deadline chirrups.
//
// The board has two buttons (requirements 5.1):
//   BOOT  hold          record a to-do while held
//   PWR   click         start / stop a long recording
//   PWR   double click  sync now
//   PWR   hold          power off
//
// The green light is on while recording: the e-paper is too slow to be the
// only sign that it is listening.

#include <Arduino.h>
#include <Wire.h>

#include "audio_io.h"
#include "buttons.h"
#include "ota.h"
#include "pins.h"
#include "power.h"
#include "recorder.h"
#include "reminder_store.h"
#include "screen.h"
#include "server_sync.h"
#include "settings.h"
#include "sg_core.h"
#include "storage.h"
#include "timekeeper.h"

// 0 = stay awake when idle (easy to debug over USB).
// 1 = deep sleep when idle and wake for the 12:00 / 00:00 syncs (phase 2).
#ifndef SG_DEEP_SLEEP
#define SG_DEEP_SLEEP 0
#endif

namespace {

enum class Mode { Idle, Todo, Long, Message, Reminder };

Mode g_mode = Mode::Idle;
uint32_t g_modeUntilMs = 0;      // when a Message / Reminder screen goes away
uint32_t g_lastActivityMs = 0;   // last button press or finished job
bool g_audioOk = false;

// Kept through deep sleep (but not through power loss):
RTC_DATA_ATTR int g_retriesDone = 0;       // failed scheduled syncs in a row
RTC_DATA_ATTR bool g_retryPending = false;
RTC_DATA_ATTR bool g_timerMeansSync = false;

const uint32_t kMessageMs = 5000;      // result screens stay for 5 seconds
const uint32_t kReminderMs = 15000;
const uint32_t kIdleSleepMs = 30000;

// ---------------------------------------------------------------- screens

void showMessage(Face face, const char* title, const char* line1 = "", const char* line2 = "",
                 uint32_t forMs = kMessageMs) {
    screen::show(face, title, line1, line2);
    g_mode = Mode::Message;
    g_modeUntilMs = millis() + forMs;
}

// "80%   3 to send   14:32".  Only redrawn when it changes (about once a minute).
void drawStatusLine() {
    char text[40];
    char clock[8] = "--:--";
    if (timekeeper::clockValid()) {
        struct tm t = timekeeper::localNow();
        strftime(clock, sizeof(clock), "%H:%M", &t);
    }
    snprintf(text, sizeof(text), "%d%%   %d to send   %s", power::batteryPercent(), storage::outboxCount(), clock);
    screen::status(text);
}

// With no SD card the device becomes a simple tester for the board itself:
// press each button and its name goes into [BRACKETS]; speak and the bar moves.
void drawSelfTest() {
    static uint32_t lastMs = 0;
    if (lastMs != 0 && millis() - lastMs < 1000) return;  // e-paper: once a second is plenty
    lastMs = millis();
    char held[32];
    snprintf(held, sizeof(held), "%s   %s", buttons::boot.down ? "[BOOT]" : "boot",
             buttons::pwr.down ? "[PWR]" : "pwr");
    if (storage::cardState() == storage::CardState::WrongFormat) {
        // A card is in and answering, but it cannot be read.  Cards of 64GB
        // and up are sold formatted "exFAT"; this needs "FAT32".
        screen::show(Face::NoCard, "card not FAT32", "format it as FAT32", "on a computer");
        screen::levelBar(-1);
        return;
    }
    screen::show(Face::NoCard, "no card", held, g_audioOk ? "speak: bar moves" : "sound chip error");
    screen::levelBar(audio_io::micLevelPercent());
}

// Everything that needs the card, done once it is mounted.
void useCard() {
    storage::recoverRecordings();  // crash safety (5.4)
    storage::purgeExpiredTrash(timekeeper::clockValid(), timekeeper::nowUnix(), settings::get().trashHours);  // 6.3
    reminder_store::load();
}

// No card at start-up?  Keep looking, so one can be pushed in at any time.
void lookForCard() {
    static uint32_t lastTryMs = 0;
    if (storage::mounted() || buttons::anyDown()) return;
    if (millis() - lastTryMs < 3000) return;
    lastTryMs = millis();
    if (!storage::begin()) return;

    settings::load(true);  // the card may carry a newer config file
    timekeeper::setTimezone(settings::get().timezone.c_str());
    storage::log("card found after start-up, settings from %s", settings::get().source.c_str());
    useCard();
    audio_io::beepStop();
    showMessage(Face::AllSynced, "card found", "ready to record", "", 2000);
}

void drawIdle() {
    static uint32_t lastStatusMs = 0;
    if (!storage::mounted()) {
        drawSelfTest();
    } else if (ota::updating()) {
        char line[24];
        snprintf(line, sizeof(line), "updating %d%%", ota::progressPercent() / 10 * 10);
        screen::show(Face::Syncing, "new firmware", line, "do not switch off");
    } else if (ota::windowOpen()) {
        screen::show(Face::Idle, "SoundGeezer", "ready for an update", "");
    } else {
        char line2[24] = "PWR: record  x2: sync";
        int overdue = reminder_store::overdueCount();
        if (overdue > 0) snprintf(line2, sizeof(line2), "%d overdue", overdue);
        screen::show(Face::Idle, "SoundGeezer", "hold BOOT: to-do", line2);
    }
    if (millis() - lastStatusMs > 2000 || lastStatusMs == 0) {
        lastStatusMs = millis();
        drawStatusLine();
    }
}

// ---------------------------------------------------------------- recording

void startRecording(recorder::Kind kind) {
    if (!storage::mounted()) {
        audio_io::toneFailure();
        bool format = storage::cardState() == storage::CardState::WrongFormat;
        showMessage(Face::NoCard, format ? "card not FAT32" : "no card", "cannot record", "", 2000);
        return;
    }
    audio_io::beepStart();  // before capture starts, so the beep is not recorded
    if (!recorder::start(kind)) {
        audio_io::toneFailure();
        showMessage(Face::Error, "card full", "sync needed");
        return;
    }
    power::led(true);
    g_mode = (kind == recorder::Kind::Todo) ? Mode::Todo : Mode::Long;
}

void recordingFailed() {
    power::led(false);
    audio_io::toneFailure();
    showMessage(Face::Error, "card full", "sync needed");
}

void stopRecording() {
    bool wasTodo = recorder::kind() == recorder::Kind::Todo;
    uint32_t seconds = recorder::elapsedSeconds();
    recorder::StopResult result = recorder::stop();
    power::led(false);
    char line[24];
    switch (result) {
        case recorder::StopResult::Saved:
            audio_io::beepStop();
            if (seconds < 60) snprintf(line, sizeof(line), "%s, %u s", wasTodo ? "to-do" : "recording", static_cast<unsigned>(seconds));
            else snprintf(line, sizeof(line), "%s, %u min", wasTodo ? "to-do" : "recording", static_cast<unsigned>(seconds / 60));
            showMessage(Face::AllSynced, "saved", line, "", 2000);
            break;
        case recorder::StopResult::TooShort:
            showMessage(Face::Idle, "too short", "hold BOOT and speak", "", 1500);
            break;
        case recorder::StopResult::Failed:
            audio_io::toneFailure();
            showMessage(Face::Error, "card error", "sync needed");
            break;
    }
}

// A to-do is a few seconds, so its screen does not change.  A long recording
// shows whole minutes: one quiet screen update a minute.
void drawRecording() {
    if (g_mode == Mode::Todo) {
        screen::show(Face::TodoListening, "listening", "let go to stop", "");
        return;
    }
    char timer[16] = "just started";
    uint32_t minutes = recorder::elapsedSeconds() / 60;
    if (minutes > 0) snprintf(timer, sizeof(timer), "%u min", static_cast<unsigned>(minutes));
    screen::show(Face::LongRecording, "recording", timer, "PWR to stop");
}

// ---------------------------------------------------------------- sync

void onSyncProgress(int number, int total, const char* name) {
    char line[24];
    snprintf(line, sizeof(line), "%d of %d", number, total);
    screen::show(Face::Syncing, "syncing", line, name);
}

// Returns true if the sync fully worked.  `manual` = started by a PWR double click.
bool doSync(bool manual) {
    screen::show(Face::Syncing, "syncing", "finding Wi-Fi", "");
    server_sync::Result r = server_sync::run(onSyncProgress);

    char line[32];
    if (r.allGood()) {
        audio_io::toneSuccess();
        snprintf(line, sizeof(line), "%d confirmed", r.confirmed);
        showMessage(Face::AllSynced, "all synced", line);
    } else {
        audio_io::toneFailure();
        if (!r.wifi) showMessage(Face::Error, "sync needed", "no Wi-Fi found");
        else if (!r.server) showMessage(Face::Error, "sync needed", "server not found");
        else {
            snprintf(line, sizeof(line), "%d of %d confirmed", r.confirmed, r.total);
            showMessage(Face::Error, "sync needed", line);
        }
    }
    drawStatusLine();

    // After a manual sync, stay on Wi-Fi for a while so new firmware can be
    // sent.  Otherwise switch Wi-Fi off to save the battery.
    bool windowOpened = manual && r.wifi && ota::openWindow(settings::get().otaWindowS);
    if (!windowOpened) server_sync::wifiOff();
    return r.allGood();
}

// ---------------------------------------------------------------- reminders

void checkReminders() {
    int index = reminder_store::nextToChirp();
    if (index < 0) return;
    const sg::Reminder& r = reminder_store::list().items[index];
    char late[24];
    sg::formatOverdue(late, sizeof(late), r.dueUnix, timekeeper::nowUnix());
    screen::show(Face::Reminder, r.title, late, r.project);
    audio_io::chirrup();
    reminder_store::markChirped(index);  // each task chirrups once
    storage::log("reminder: %s", r.title);
    g_mode = Mode::Reminder;
    g_modeUntilMs = millis() + kReminderMs;
}

// ---------------------------------------------------------------- off and sleep

void powerOff() {
    storage::log("power off");
    screen::show(Face::Off, "off", "hold PWR to start", "");
    screen::status("");
    screen::powerDown();  // the "off" picture stays on the glass
    power::off();
}

// Phase 2: sleep until the next scheduled sync or reminder.
void sleepUntilNextJob() {
    const Settings& s = settings::get();
    int64_t syncWait = 3600;  // clock unknown: try again in an hour
    if (g_retryPending) {
        int retry = sg::retryDelaySeconds(g_retriesDone, s.retryIntervalMin, s.retryWindowMin);
        if (retry > 0) syncWait = retry;
        else g_retryPending = false;  // out of retries: wait for the next scheduled time
    }
    if (!g_retryPending) {
        g_retriesDone = 0;
        if (timekeeper::clockValid()) {
            syncWait = sg::secondsUntilNextSync(timekeeper::secondOfDay(), s.syncMinutes, s.syncCount);
        }
    }
    int64_t chirpWait = reminder_store::secondsUntilNextChirp();
    g_timerMeansSync = chirpWait < 0 || syncWait <= chirpWait;
    int64_t wait = g_timerMeansSync ? syncWait : chirpWait;
    if (wait < 5) wait = 5;

    // Leave a picture behind that says what is going on.
    char next[24] = "";
    if (timekeeper::clockValid()) {
        time_t when = static_cast<time_t>(timekeeper::nowUnix() + syncWait);
        struct tm local;
        localtime_r(&when, &local);
        strftime(next, sizeof(next), "next sync %H:%M", &local);
    }
    char status[40];
    snprintf(status, sizeof(status), "%d%%   %d to send", power::batteryPercent(), storage::outboxCount());
    screen::show(Face::Asleep, "asleep", "hold BOOT: to-do", next);
    screen::status(status);

    storage::log("sleeping for %ld s", static_cast<long>(wait));
    server_sync::wifiOff();
    screen::powerDown();
    power::deepSleep(static_cast<uint64_t>(wait));
}

}  // namespace

// ================================================================ setup

void setup() {
    power::holdOn();  // FIRST: keep the board switched on
    Serial.begin(115200);

    power::begin();   // screen and sound chip supplies on
    buttons::begin();
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

    screen::begin();
    screen::show(Face::Idle, "SoundGeezer", "starting...", "");

    bool card = storage::begin();
    settings::load(card);
    timekeeper::begin(settings::get().timezone.c_str());
    g_audioOk = audio_io::begin();

    storage::log("boot %u, settings from %s, card %s, sound %s, clock %s", static_cast<unsigned>(timekeeper::bootCount()),
                 settings::get().source.c_str(), card ? "ok" : "MISSING", g_audioOk ? "ok" : "ERROR",
                 !timekeeper::clockValid() ? "not set" : timekeeper::fromChip() ? "from clock chip" : "kept through sleep");

    if (!card) {
        Serial.println(storage::cardState() == storage::CardState::WrongFormat
                           ? "SD card: a card answers but cannot be read. Format it as FAT32 (not exFAT)."
                           : "SD card: nothing answers. No card, or it is not pushed fully in.");
    }
    if (card) useCard();
    g_lastActivityMs = millis();

    if (power::wokenByBootButton() && buttons::adoptHeldBoot()) {
        // Woken from sleep by BOOT, and it is still held: that is a to-do.
        // (The first second or so, while the device was starting, is lost.)
        startRecording(recorder::Kind::Todo);
    } else if (power::wakeReason() == power::WakeReason::Timer && g_timerMeansSync) {
        // Woken by the timer for a scheduled sync.
        bool ok = doSync(false);
        g_retryPending = !ok;
        g_retriesDone = ok ? 0 : g_retriesDone + 1;
    }
}

// ================================================================ loop

void loop() {
    buttons::update();
    uint32_t now = millis();
    if (buttons::anyDown()) g_lastActivityMs = now;

    if (buttons::pwr.longPressed && !recorder::isRecording() && !ota::updating()) powerOff();

    switch (g_mode) {
        case Mode::Idle:
            ota::handle();
            if (ota::updating()) {
                g_lastActivityMs = now;
            } else if (buttons::boot.pressed) {
                startRecording(recorder::Kind::Todo);
            } else if (buttons::pwr.singleClick) {
                startRecording(recorder::Kind::Long);
            } else if (buttons::pwr.doubleClick) {
                ota::closeWindow();
                doSync(true);
            } else {
                checkReminders();
                lookForCard();
            }
            if (g_mode == Mode::Idle) drawIdle();
            break;

        case Mode::Todo:
            if (!recorder::service()) {  // stopped by itself: card full or write error
                recordingFailed();
            } else if (buttons::boot.released || !buttons::boot.down) {
                stopRecording();
            } else {
                drawRecording();
            }
            g_lastActivityMs = now;
            break;

        case Mode::Long:
            // BOOT is ignored during a long recording (requirements 5.1).
            if (!recorder::service()) {
                recordingFailed();
            } else if (buttons::pwr.clicked) {
                stopRecording();
                buttons::swallow();  // that click must not also count towards a double click
            } else {
                drawRecording();
            }
            g_lastActivityMs = now;
            break;

        case Mode::Message:
            ota::handle();
            if (buttons::boot.pressed) {
                // No need to wait for the message to go away: record straight off.
                g_mode = Mode::Idle;
                startRecording(recorder::Kind::Todo);
            } else if (buttons::pwr.pressed || static_cast<int32_t>(now - g_modeUntilMs) >= 0) {
                if (buttons::pwr.pressed) buttons::swallow();  // that press only dismissed the message
                g_mode = Mode::Idle;
            }
            g_lastActivityMs = now;
            break;

        case Mode::Reminder:
            ota::handle();
            // Any button dismisses it (and does nothing else); otherwise it times out.
            if (buttons::anyPressed() || static_cast<int32_t>(now - g_modeUntilMs) >= 0) {
                buttons::swallow();
                g_mode = Mode::Idle;
            }
            g_lastActivityMs = now;
            break;
    }

#if SG_DEEP_SLEEP
    bool busy = g_mode != Mode::Idle || ota::windowOpen() || buttons::anyDown();
    if (!busy && now - g_lastActivityMs > kIdleSleepMs) sleepUntilNextJob();
#else
    // Phase 1: stay awake.  The e-paper needs no power to keep showing the idle face.
    (void)sleepUntilNextJob;
    (void)kIdleSleepMs;
#endif

    delay(5);
}
