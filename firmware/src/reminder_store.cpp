#include "reminder_store.h"

#include <ArduinoJson.h>

#include "settings.h"
#include "storage.h"
#include "timekeeper.h"

namespace {

sg::ReminderList g_list;
const char* kPath = "/reminders.json";

void copyText(char* to, size_t size, const char* from) {
    strncpy(to, from ? from : "", size - 1);
    to[size - 1] = '\0';
}

// Both the server's answer and our saved file use the same field names.
bool parse(const String& json, sg::ReminderList& out) {
    JsonDocument doc;
    if (deserializeJson(doc, json)) return false;
    out.count = 0;
    for (JsonObject item : doc["reminders"].as<JsonArray>()) {
        if (out.count >= sg::kMaxReminders) break;
        sg::Reminder& r = out.items[out.count++];
        copyText(r.id, sizeof(r.id), item["id"]);
        copyText(r.title, sizeof(r.title), item["title"]);
        copyText(r.project, sizeof(r.project), item["project"]);
        r.dueUnix = item["due_unix"] | static_cast<int64_t>(0);
        r.chirped = item["chirped"] | false;
    }
    return true;
}

void save() {
    if (!storage::mounted()) return;  // no card: the list lives in memory only
    JsonDocument doc;
    JsonArray items = doc["reminders"].to<JsonArray>();
    for (int i = 0; i < g_list.count; i++) {
        JsonObject item = items.add<JsonObject>();
        item["id"] = g_list.items[i].id;
        item["title"] = g_list.items[i].title;
        item["project"] = g_list.items[i].project;
        item["due_unix"] = g_list.items[i].dueUnix;
        item["chirped"] = g_list.items[i].chirped;
    }
    // Overwritten in place (the firmware never deletes outside /trash/). If
    // power is lost mid-write the list is simply fetched again at the next sync.
    File f = storage::card().open(kPath, FILE_WRITE);
    if (!f) return;
    serializeJson(doc, f);
    f.close();
}

}  // namespace

namespace reminder_store {

void load() {
    g_list.count = 0;
    if (!storage::mounted()) return;
    File f = storage::card().open(kPath, FILE_READ);
    if (!f) return;
    String json = f.readString();
    f.close();
    parse(json, g_list);
}

void replaceWith(const String& serverJson) {
    static sg::ReminderList fresh;  // static: too big for the stack
    if (!parse(serverJson, fresh)) return;  // keep the old list if the answer was garbled
    sg::carryOverChirped(g_list, fresh);
    g_list = fresh;
    save();
}

sg::ReminderList& list() { return g_list; }

void markChirped(int index) {
    if (index < 0 || index >= g_list.count) return;
    g_list.items[index].chirped = true;
    save();
}

int overdueCount() { return sg::countOverdue(g_list, timekeeper::clockValid(), timekeeper::nowUnix()); }

int nextToChirp() {
    const Settings& s = settings::get();
    return sg::nextToChirp(g_list, timekeeper::clockValid(), timekeeper::nowUnix(), timekeeper::minuteOfDay(),
                           s.quietStartMin, s.quietEndMin);
}

int64_t secondsUntilNextChirp() {
    const Settings& s = settings::get();
    return sg::secondsUntilNextChirp(g_list, timekeeper::clockValid(), timekeeper::nowUnix(),
                                     timekeeper::secondOfDay(), s.quietStartMin, s.quietEndMin);
}

}  // namespace reminder_store
