// Deadline reminders (requirements 6.6).
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sg_schedule.h"

namespace sg {

constexpr int kMaxReminders = 24;

struct Reminder {
    char id[40];       // e.g. "TODO_20261201_143210"
    char title[72];
    char project[32];
    int64_t dueUnix;   // the deadline
    bool chirped;      // has the chirrup already been played for this one?
};

struct ReminderList {
    Reminder items[kMaxReminders];
    int count = 0;
};

inline bool isOverdue(const Reminder& r, int64_t nowUnix) { return r.dueUnix <= nowUnix; }

inline int countOverdue(const ReminderList& list, bool clockValid, int64_t nowUnix) {
    if (!clockValid) return 0;  // without a clock we cannot know
    int n = 0;
    for (int i = 0; i < list.count; i++) n += isOverdue(list.items[i], nowUnix) ? 1 : 0;
    return n;
}

// The next reminder that should chirrup right now, or -1.
// Nothing chirrups with an invalid clock or during quiet hours.
inline int nextToChirp(const ReminderList& list, bool clockValid, int64_t nowUnix, int minuteOfDay,
                       int quietStartMin, int quietEndMin) {
    if (!clockValid) return -1;
    if (inQuietHours(minuteOfDay, quietStartMin, quietEndMin)) return -1;
    for (int i = 0; i < list.count; i++) {
        if (isOverdue(list.items[i], nowUnix) && !list.items[i].chirped) return i;
    }
    return -1;
}

// Seconds until the device should wake to chirrup, or -1 if nothing is waiting.
// Deadlines that have passed (or will pass) inside quiet hours wait for them to end.
inline int64_t secondsUntilNextChirp(const ReminderList& list, bool clockValid, int64_t nowUnix,
                                     int secondOfDay, int quietStartMin, int quietEndMin) {
    if (!clockValid) return -1;
    int64_t best = -1;
    for (int i = 0; i < list.count; i++) {
        const Reminder& r = list.items[i];
        if (r.chirped) continue;
        int64_t wait = r.dueUnix > nowUnix ? r.dueUnix - nowUnix : 0;
        // What will the local time of day be at that moment?
        int thenSecondOfDay = static_cast<int>((secondOfDay + wait) % kSecondsPerDay);
        wait += secondsUntilQuietEnds(thenSecondOfDay, quietStartMin, quietEndMin);
        if (best < 0 || wait < best) best = wait;
    }
    return best;
}

// When a fresh list arrives from the server, remember which tasks have already
// chirruped so they do not chirrup again.
inline void carryOverChirped(const ReminderList& old, ReminderList& fresh) {
    for (int i = 0; i < fresh.count; i++) {
        fresh.items[i].chirped = false;
        for (int j = 0; j < old.count; j++) {
            if (strcmp(old.items[j].id, fresh.items[i].id) == 0 &&
                old.items[j].dueUnix == fresh.items[i].dueUnix) {
                fresh.items[i].chirped = old.items[j].chirped;
            }
        }
    }
}

// "due 2h ago", "due 3d ago", "due now".
inline void formatOverdue(char* out, size_t outSize, int64_t dueUnix, int64_t nowUnix) {
    int64_t late = nowUnix - dueUnix;
    if (late < 60) snprintf(out, outSize, "due now");
    else if (late < 3600) snprintf(out, outSize, "due %dm ago", static_cast<int>(late / 60));
    else if (late < 48 * 3600) snprintf(out, outSize, "due %dh ago", static_cast<int>(late / 3600));
    else snprintf(out, outSize, "due %dd ago", static_cast<int>(late / 86400));
}

}  // namespace sg
