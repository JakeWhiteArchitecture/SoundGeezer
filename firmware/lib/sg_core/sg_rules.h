// The safety rules (requirements 6.2 and 6.4).
//
// These are deliberately tiny functions so that the rules live in ONE place,
// are easy to read, and are tested on a normal computer:
//
//   * No file enters /trash/ without a matching server hash.
//   * Trash is only purged when the clock is known to be right.
//   * No file outside /trash/ is ever deleted (see storage.cpp - the only
//     code that deletes anything goes through pathIsInTrash()).
#pragma once

#include <stdint.h>
#include <string.h>

namespace sg {

inline bool isLowerHex64(const char* s) {
    if (s == nullptr || strlen(s) != 64) return false;
    for (int i = 0; i < 64; i++) {
        bool ok = (s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f');
        if (!ok) return false;
    }
    return true;
}

// An upload is confirmed ONLY when the server says "stored" and its SHA-256 is
// exactly the one the device worked out.  Anything else means "keep the file".
inline bool uploadConfirmed(int httpStatus, const char* serverStatus, const char* deviceSha256,
                            const char* serverSha256) {
    if (httpStatus != 200) return false;
    if (serverStatus == nullptr || strcmp(serverStatus, "stored") != 0) return false;
    if (!isLowerHex64(deviceSha256) || !isLowerHex64(serverSha256)) return false;
    return strcmp(deviceSha256, serverSha256) == 0;
}

// May a trash file moved at `unixMoved` be deleted now?
inline bool trashExpired(bool clockValid, int64_t nowUnix, int64_t unixMoved, int trashHours) {
    if (!clockValid) return false;        // clock unknown: never purge
    if (unixMoved > nowUnix) return false; // "moved in the future": clock trouble, leave it
    return nowUnix - unixMoved >= static_cast<int64_t>(trashHours) * 3600;
}

// The only folder the firmware may delete from.
inline bool pathIsInTrash(const char* path) {
    return path != nullptr && strncmp(path, "/trash/", 7) == 0 && strstr(path, "..") == nullptr &&
           path[7] != '\0';
}

}  // namespace sg
