#include "server_sync.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <mbedtls/sha256.h>

#include "reminder_store.h"
#include "settings.h"
#include "sg_core.h"
#include "storage.h"
#include "timekeeper.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef SG_ROOT_CA_PEM
#define SG_ROOT_CA_PEM ""
#endif

namespace {

String g_rootCa;  // certificate used to check an https:// server is really ours

// The server's root certificate: /ca.pem on the card, else built in.
void loadRootCa() {
    g_rootCa = SG_ROOT_CA_PEM;
    if (!storage::mounted()) return;
    File f = storage::card().open("/ca.pem", FILE_READ);
    if (f) {
        g_rootCa = f.readString();
        f.close();
    }
}

bool connectWifi() {
    const Settings& s = settings::get();
    if (s.wifiCount == 0) return false;
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("soundgeezer");
    WiFiMulti multi;
    for (int i = 0; i < s.wifiCount; i++) multi.addAP(s.wifi[i].ssid.c_str(), s.wifi[i].password.c_str());
    for (int attempt = 0; attempt < 3; attempt++) {
        if (multi.run(8000) == WL_CONNECTED) return true;
    }
    return false;
}

// "http://host:8765/upload" -> "http://host:8765/health"
String sibling(const String& uploadUrl, const char* endpoint) {
    int slash = uploadUrl.lastIndexOf('/');
    return uploadUrl.substring(0, slash + 1) + endpoint;
}

// Start a request.  https:// is only allowed with a certificate to check
// against - the firmware never talks to an unverified server.
bool beginRequest(HTTPClient& http, NetworkClient& plain, NetworkClientSecure& secure, const String& url) {
    http.setConnectTimeout(6000);
    http.setTimeout(30000);
    if (url.startsWith("https://")) {
        if (g_rootCa.length() < 100) {
            storage::log("no root certificate: cannot use %s", url.c_str());
            return false;
        }
        secure.setCACert(g_rootCa.c_str());
        return http.begin(secure, url);
    }
    return http.begin(plain, url);
}

bool serverAnswers(const String& uploadUrl) {
    if (uploadUrl.length() == 0) return false;
    HTTPClient http;
    NetworkClient plain;
    NetworkClientSecure secure;
    if (!beginRequest(http, plain, secure, sibling(uploadUrl, "health"))) return false;
    int code = http.GET();
    http.end();
    return code == 200;
}

// SHA-256 of a file, read in small pieces.  Empty string on failure.
String sha256OfFile(const String& path) {
    File f = storage::card().open(path, FILE_READ);
    if (!f) return "";
    static uint8_t buffer[8192];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    for (;;) {
        size_t got = f.read(buffer, sizeof(buffer));
        if (got == 0) break;
        mbedtls_sha256_update(&ctx, buffer, got);
    }
    f.close();
    uint8_t digest[32];
    mbedtls_sha256_finish(&ctx, digest);
    mbedtls_sha256_free(&ctx);

    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    return String(hex);
}

// Upload one file.  True ONLY when the server confirmed it with a matching hash.
bool uploadOne(const String& uploadUrl, const String& name) {
    String path = String("/outbox/") + name;
    String deviceHash = sha256OfFile(path);
    if (deviceHash.length() != 64) {
        storage::log("%s: could not read the file to hash it", name.c_str());
        return false;
    }

    File f = storage::card().open(path, FILE_READ);
    if (!f) return false;

    HTTPClient http;
    NetworkClient plain;
    NetworkClientSecure secure;
    if (!beginRequest(http, plain, secure, uploadUrl)) {
        f.close();
        return false;
    }
    http.addHeader("Authorization", String("Bearer ") + settings::get().token);
    http.addHeader("X-Filename", name);
    http.addHeader("X-SHA256", deviceHash);
    http.addHeader("X-Recorded-Type", sg::recordedTypeFor(name.c_str()));
    http.addHeader("Content-Type", "audio/wav");

    // Streams straight from the card in chunks; the file is never held in memory.
    int code = http.sendRequest("POST", &f, f.size());
    String body = code > 0 ? http.getString() : String("");
    http.end();
    f.close();

    JsonDocument reply;
    deserializeJson(reply, body);
    const char* status = reply["status"] | "";
    const char* serverHash = reply["sha256"] | "";

    if (!sg::uploadConfirmed(code, status, deviceHash.c_str(), serverHash)) {
        storage::log("%s NOT confirmed (http %d, status '%s') - kept in outbox", name.c_str(), code, status);
        return false;
    }
    if (!storage::moveToTrash(name.c_str(), timekeeper::nowUnix())) {
        storage::log("%s confirmed but could not be moved to trash - kept in outbox", name.c_str());
        return false;
    }
    storage::log("%s confirmed by server", name.c_str());
    return true;
}

bool fetchReminders(const String& uploadUrl) {
    HTTPClient http;
    NetworkClient plain;
    NetworkClientSecure secure;
    if (!beginRequest(http, plain, secure, sibling(uploadUrl, "reminders"))) return false;
    http.addHeader("Authorization", String("Bearer ") + settings::get().token);
    int code = http.GET();
    String body = code == 200 ? http.getString() : String("");
    http.end();
    if (code != 200) return false;
    reminder_store::replaceWith(body);
    return true;
}

}  // namespace

namespace server_sync {

Result run(ProgressFn progress) {
    Result result;
    const Settings& s = settings::get();
    std::vector<String> waiting = storage::listOutbox();
    result.total = waiting.size();

    result.wifi = connectWifi();
    if (!result.wifi) {
        storage::log("sync: no known Wi-Fi found");
        return result;
    }

    // Requirements 6.5: set the clock at every successful Wi-Fi connection.
    if (!timekeeper::syncFromNtp(s.timezone.c_str())) storage::log("sync: could not get the time");

    // Home network address first, then the internet one.
    loadRootCa();
    String url;
    if (serverAnswers(s.lanServerUrl)) url = s.lanServerUrl;
    else if (serverAnswers(s.serverUrl)) url = s.serverUrl;
    if (url.length() == 0) {
        storage::log("sync: server not reachable");
        return result;
    }
    result.server = true;

    for (int i = 0; i < result.total; i++) {
        if (progress) progress(i + 1, result.total, waiting[i].c_str());
        if (uploadOne(url, waiting[i])) result.confirmed++;
        // A failure never stops the run: carry on with the next file.
    }

    result.reminders = fetchReminders(url);
    storage::log("sync: %d of %d confirmed", result.confirmed, result.total);
    return result;
}

bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }

void wifiOff() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
}

}  // namespace server_sync
