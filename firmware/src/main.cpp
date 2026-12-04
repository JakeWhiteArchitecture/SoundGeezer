// SoundGeezer firmware - the main program.
//
// PHASE 1 (this file): record to-dos and long recordings to the SD card, sync
// them to the server on a PWR press, plain text on screen, over-the-air
// updates, and a self-test screen when there is no SD card.
//
// PHASE 2 hooks already here: scheduled sync with deep sleep (switch on with
// SG_DEEP_SLEEP below), deadline chirrups, and the Face names used by screen.cpp.
//
// Buttons (requirements 5.1):
//   PLUS  hold        record a to-do while held
//   BOOT  press       start / stop a long recording
//   PWR   short press sync now          PWR long press: power off

#include <Arduino.h>

#include "audio_io.h"
#include "buttons.h"
#include "ota.h"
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
uint32_t g_screenOnUntilMs = 0;  // during long recordings the screen is mostly off
bool g_audioOk = false;

// Kept through deep sleep (but not through power loss):
RTC_DATA_ATTR int g_retriesDone = 0;       // failed scheduled syncs in a row
RTC_DATA_ATTR bool g_retryPending = false;
RTC_DATA_ATTR bool g_timerMeansSync = false;

const uint32_t kMessageMs = 5000;      // result screens stay for 5 seconds
const uint32_t kReminderMs = 15000;
const uint32_t kIdleSleepMs = 30000;
const uint32_t kMeetingScreenMs = 15000;

// ---------------------------------------------------------------- screens

void showMessage(Face face, const char* title, const char* line1 = "", const char* line2 = "",
                 uint32_t forMs = kMessageMs) {
    screen::backlight(true);
    screen::show(face, title, line1, line2);
    g_mode = Mode::Message;
    g_modeUntilMs = millis() + forMs;
}

void drawStatusLine() {
    char text[48];
    char clock[8] = "--:--";
    if (timekeeper::clockValid()) {
        struct tm t = timekeeper::localNow();
        strftime(clock, sizeof(clock), "%H:%M", &t);
    }
    int overdue = reminder_store::overdueCount();
    if (overdue > 0) {
        snprintf(text, sizeof(text), "%d%%  %d waiting  %s  %d overdue", power::batteryPercent(),
                 storage::outboxCount(), clock, overdue);
    } else {
        snprintf(text, sizeof(text), "%d%%   %d waiting   %s", power::batteryPercent(), storage::outboxCount(), clock);
    }
    screen::status(text);
}

// With no SD card the device becomes a simple tester for the board itself.
void drawSelfTest() {
    char held[32];
    snprintf(held, sizeof(held), "%s %s %s", buttons::boot.down ? "[BOOT]" : " boot ",
             buttons::pwr.down ? "[PWR]" : " pwr ", buttons::plus.down ? "[PLUS]" : " plus ");
    screen::show(Face::NoCard, "no card", held, g_audioOk ? "speak: bar moves" : "audio chip error");
    screen::levelBar(audio_io::micLevelPercent());
}

void drawIdle() {
    static uint32_t lastStatusMs = 0;
    if (!storage::mounted()) {
        drawSelfTest();
    } else if (ota::windowOpen()) {
        char line[24];
        if (ota::updating()) snprintf(line, sizeof(line), "updating %d%%", ota::progressPercent());
        else snprintf(line, sizeof(line), "update window %us", static_cast<unsigned>(ota::secondsLeft()));
        screen::show(Face::Idle, "SoundGeezer", line, "");
    } else {
        screen::show(Face::Idle, "SoundGeezer", "hold PLUS: to-do", "BOOT: long  PWR: sync");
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
        showMessage(Face::NoCard, "no card", "cannot record", "", 2000);
        return;
    }
    audio_io::beepStart();  // before capture starts, so the beep is not recorded
    if (!recorder::start(kind)) {
        audio_io::toneFailure();
        showMessage(Face::Error, "card full", "sync needed");
        return;
    }
    g_mode = (kind == recorder::Kind::Todo) ? Mode::Todo : Mode::Long;
    g_screenOnUntilMs = millis() + kMeetingScreenMs;
    screen::backlight(true);
}

void stopRecording() {
    recorder::StopResult result = recorder::stop();
    screen::backlight(true);
    switch (result) {
        case recorder::StopResult::Saved:
            audio_io::beepStop();
            showMessage(Face::Idle, "saved", recorder::fileName(), "", 2000);
            break;
        case recorder::StopResult::TooShort:
            showMessage(Face::Idle, "too short", "hold PLUS to record", "", 1500);
            break;
        case recorder::StopResult::Failed:
            audio_io::toneFailure();
            showMessage(Face::Error, "card error", "sync needed");
            break;
    }
}

void drawRecording() {
    char timer[16];
    uint32_t s = recorder::elapsedSeconds();
    snprintf(timer, sizeof(timer), "%02u:%02u", static_cast<unsigned>(s / 60), static_cast<unsigned>(s % 60));
    if (g_mode == Mode::Todo) screen::show(Face::TodoListening, "to-do", timer, "release to stop");
    else screen::show(Face::LongRecording, "recording", timer, "BOOT to stop");
}

// ---------------------------------------------------------------- sync

void onSyncProgress(int number, int total, const char* name) {
    char line[24];
    snprintf(line, sizeof(line), "%d of %d", number, total);
    screen::show(Face::Syncing, "syncing", line, name);
}

// Returns true if the sync fully worked.  `manual` = started by a PWR press.
bool doSync(bool manual) {
    screen::backlight(true);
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
    screen::backlight(true);
    screen::show(Face::Reminder, r.title, late, r.project);
    audio_io::chirrup();
    reminder_store::markChirped(index);  // each task chirrups once
    storage::log("reminder: %s", r.title);
    g_mode = Mode::Reminder;
    g_modeUntilMs = millis() + kReminderMs;
}

// ---------------------------------------------------------------- sleep (phase 2)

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

    storage::log("sleeping for %ld s", static_cast<long>(wait));
    server_sync::wifiOff();
    screen::backlight(false);
    power::deepSleep(static_cast<uint64_t>(wait));
}

}  // namespace

// ================================================================ setup

void setup() {
    power::holdOn();  // FIRST: keep the board switched on
    Serial.begin(115200);

    power::begin();
    buttons::begin();
    screen::begin();
    screen::show(Face::Idle, "SoundGeezer", "starting...", "");

    bool card = storage::begin();
    settings::load(card);
    timekeeper::begin(settings::get().timezone.c_str());
    g_audioOk = audio_io::begin();

    storage::log("boot %u, settings from %s, card %s, audio %s, clock %s", static_cast<unsigned>(timekeeper::bootCount()),
                 settings::get().source.c_str(), card ? "ok" : "MISSING", g_audioOk ? "ok" : "ERROR",
                 timekeeper::clockValid() ? "valid" : "not set");

    if (card) {
        storage::recoverRecordings();  // crash safety (5.4)
        storage::purgeExpiredTrash(timekeeper::clockValid(), timekeeper::nowUnix(), settings::get().trashHours);  // 6.3
        reminder_store::load();
    }

    // Woken by the timer for a scheduled sync?
    if (power::wakeReason() == power::WakeReason::Timer && g_timerMeansSync) {
        bool ok = doSync(false);
        g_retryPending = !ok;
        g_retriesDone = ok ? 0 : g_retriesDone + 1;
    }
    g_lastActivityMs = millis();
}

// ================================================================ loop

void loop() {
    buttons::update();
    uint32_t now = millis();
    if (buttons::anyDown()) g_lastActivityMs = now;

    if (buttons::pwr.longPressed && !recorder::isRecording() && !ota::updating()) {
        screen::show(Face::Idle, "goodbye", "", "");
        storage::log("power off");
        delay(600);
        power::off();
    }

    switch (g_mode) {
        case Mode::Idle:
            ota::handle();
            if (ota::updating()) {
                g_lastActivityMs = now;
            } else if (buttons::plus.pressed) {
                startRecording(recorder::Kind::Todo);
            } else if (buttons::boot.clicked) {
                startRecording(recorder::Kind::Long);
            } else if (buttons::pwr.clicked) {
                ota::closeWindow();
                doSync(true);
            } else {
                checkReminders();
            }
            if (g_mode == Mode::Idle) drawIdle();
            break;

        case Mode::Todo:
            if (!recorder::service()) {  // stopped by itself: card full or write error
                audio_io::toneFailure();
                showMessage(Face::Error, "card full", "sync needed");
            } else if (buttons::plus.released || !buttons::plus.down) {
                stopRecording();
            } else {
                drawRecording();
            }
            break;

        case Mode::Long:
            // A PLUS press here is ignored (requirements 5.1); it just wakes the screen.
            if (!recorder::service()) {
                screen::backlight(true);
                audio_io::toneFailure();
                showMessage(Face::Error, "card full", "sync needed");
            } else if (buttons::boot.clicked) {
                stopRecording();
            } else {
                if (buttons::anyPressed()) g_screenOnUntilMs = now + 5000;
                bool on = static_cast<int32_t>(g_screenOnUntilMs - now) > 0;
                screen::backlight(on);
                if (on) drawRecording();
            }
            g_lastActivityMs = now;
            break;

        case Mode::Message:
        case Mode::Reminder:
            ota::handle();
            // Any button dismisses (and silences) it; otherwise it times out.
            if (buttons::anyPressed() || static_cast<int32_t>(now - g_modeUntilMs) >= 0) {
                g_mode = Mode::Idle;
                g_lastActivityMs = now;
            }
            break;
    }

#if SG_DEEP_SLEEP
    bool busy = g_mode != Mode::Idle || ota::windowOpen() || buttons::anyDown();
    if (!busy && now - g_lastActivityMs > kIdleSleepMs) sleepUntilNextJob();
#else
    // Phase 1: stay awake, just turn the screen light off after a minute.
    if (g_mode == Mode::Idle && storage::mounted()) screen::backlight(now - g_lastActivityMs < 60000);
    (void)sleepUntilNextJob;
#endif

    delay(5);
}
