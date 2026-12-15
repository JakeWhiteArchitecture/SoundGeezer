#include "storage.h"

#include <SD_MMC.h>
#include <algorithm>
#include <driver/sdmmc_host.h>
#include <sdmmc_cmd.h>
#include <stdarg.h>

#include "pins.h"
#include "sg_core.h"
#include "timekeeper.h"

namespace {

bool g_mounted = false;
storage::CardState g_state = storage::CardState::NotFound;

// The card would not mount.  Ask it directly whether it is there at all.
// A card that answers but will not mount is nearly always formatted exFAT
// (how cards of 64GB and up are sold), which this firmware cannot read.
bool cardAnswers() {
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.flags = SDMMC_HOST_FLAG_1BIT;
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;  // slow and steady: this is only a "hello"

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = static_cast<gpio_num_t>(PIN_SD_CLK);
    slot.cmd = static_cast<gpio_num_t>(PIN_SD_CMD);
    slot.d0 = static_cast<gpio_num_t>(PIN_SD_D0);
    // Not wired on this board.  They MUST be "not connected" here: the
    // default numbers belong to other parts of the board (the microphone).
    slot.d1 = GPIO_NUM_NC;
    slot.d2 = GPIO_NUM_NC;
    slot.d3 = GPIO_NUM_NC;
    slot.width = 1;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    if (sdmmc_host_init() != ESP_OK) return false;
    bool answers = false;
    if (sdmmc_host_init_slot(SDMMC_HOST_SLOT_1, &slot) == ESP_OK) {
        static sdmmc_card_t card;  // static: it is big, keep it off the stack
        answers = sdmmc_card_init(&host, &card) == ESP_OK;
    }
    sdmmc_host_deinit();
    return answers;
}

// Some versions give "/outbox/x.wav" from File::name(), some give "x.wav".
String baseName(const char* nameOrPath) {
    const char* slash = strrchr(nameOrPath, '/');
    return String(slash ? slash + 1 : nameOrPath);
}

// Run `visit(name, size)` for every plain file in a folder.
template <typename Visitor>
void forEachFile(const char* folder, Visitor visit) {
    File dir = SD_MMC.open(folder);
    if (!dir || !dir.isDirectory()) return;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        if (!f.isDirectory()) visit(baseName(f.name()), static_cast<uint64_t>(f.size()));
        f.close();
    }
    dir.close();
}

// THE ONLY PLACE A FILE IS EVER DELETED.
bool purgeTrashFile(const String& name) {
    String path = String("/trash/") + name;
    if (!sg::pathIsInTrash(path.c_str())) return false;  // belt and braces
    return SD_MMC.remove(path);
}

}  // namespace

namespace storage {

bool begin() {
    g_mounted = false;
    g_state = CardState::NotFound;
    // This board wires up one data line only, so the card runs in "1-bit" mode.
    if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) return false;
    bool ok = SD_MMC.begin("/sdcard", true /* 1-bit */, false /* never format the card */);
    if (ok && SD_MMC.cardType() == CARD_NONE) ok = false;
    if (!ok) {
        SD_MMC.end();
        g_state = cardAnswers() ? CardState::WrongFormat : CardState::NotFound;
        return false;
    }
    for (const char* folder : {"/recording", "/outbox", "/trash"}) {
        if (!SD_MMC.exists(folder)) SD_MMC.mkdir(folder);
    }
    g_mounted = true;
    g_state = CardState::Ok;
    return true;
}

bool mounted() { return g_mounted; }
CardState cardState() { return g_state; }
fs::FS& card() { return SD_MMC; }

int recoverRecordings() {
    if (!g_mounted) return 0;
    std::vector<String> found;
    forEachFile("/recording", [&](const String& name, uint64_t) { found.push_back(name); });

    int rescued = 0;
    for (const String& name : found) {
        String path = String("/recording/") + name;
        File f = SD_MMC.open(path, "r+");  // read + write, keeps the contents
        if (f) {
            // Work out the real audio length from the file length and rewrite
            // the header to match (the last header update may be 10s stale).
            uint8_t header[sg::kWavHeaderSize];
            sg::writeWavHeader(header, sg::wavDataBytesForFileSize(f.size()));
            if (f.size() >= sg::kWavHeaderSize) {
                f.seek(0);
                f.write(header, sizeof(header));
            }
            f.close();
        }
        // Even a file we could not repair is kept and queued - never deleted.
        if (moveToOutbox(name.c_str())) {
            rescued++;
            log("recovered %s after an unclean stop", name.c_str());
        }
    }
    return rescued;
}

int purgeExpiredTrash(bool clockValid, int64_t nowUnix, int trashHours) {
    if (!g_mounted || !clockValid) return 0;  // no clock = no purging at all
    std::vector<String> expired;
    forEachFile("/trash", [&](const String& name, uint64_t) {
        int64_t moved = 0;
        if (sg::parseTrashMoveTime(name.c_str(), &moved) &&
            sg::trashExpired(clockValid, nowUnix, moved, trashHours)) {
            expired.push_back(name);
        }
    });
    int removed = 0;
    for (const String& name : expired) removed += purgeTrashFile(name) ? 1 : 0;
    if (removed) log("purged %d old file(s) from trash", removed);
    return removed;
}

bool purgeOldestTrash() {
    if (!g_mounted) return false;
    String oldest;
    int64_t oldestMoved = INT64_MAX;
    forEachFile("/trash", [&](const String& name, uint64_t) {
        int64_t moved = 0;
        if (sg::parseTrashMoveTime(name.c_str(), &moved) && moved < oldestMoved) {
            oldestMoved = moved;
            oldest = name;
        }
    });
    if (oldest.length() == 0) return false;
    log("card nearly full: purging %s early", oldest.c_str());
    return purgeTrashFile(oldest);
}

uint64_t freeBytes() {
    if (!g_mounted) return 0;
    return SD_MMC.totalBytes() - SD_MMC.usedBytes();
}

bool ensureFreeBytes(uint64_t needed) {
    if (!g_mounted) return false;
    while (freeBytes() < needed) {
        if (!purgeOldestTrash()) return false;  // trash is empty and still full
    }
    return true;
}

std::vector<String> listOutbox() {
    std::vector<String> names;
    if (!g_mounted) return names;
    forEachFile("/outbox", [&](const String& name, uint64_t) {
        if (sg::endsWithWav(name.c_str())) names.push_back(name);
    });
    std::sort(names.begin(), names.end(), [](const String& a, const String& b) {
        return strcmp(sg::sortKey(a.c_str()), sg::sortKey(b.c_str())) < 0;
    });
    return names;
}

int outboxCount() {
    int count = 0;
    if (g_mounted) forEachFile("/outbox", [&](const String& name, uint64_t) {
        count += sg::endsWithWav(name.c_str()) ? 1 : 0;
    });
    return count;
}

bool moveToOutbox(const char* name) {
    if (!g_mounted) return false;
    return SD_MMC.rename(String("/recording/") + name, String("/outbox/") + name);
}

bool moveToTrash(const char* name, int64_t nowUnix) {
    if (!g_mounted) return false;
    char trashName[sg::kMaxName + 24];
    sg::formatTrashName(trashName, sizeof(trashName), nowUnix, name);
    return SD_MMC.rename(String("/outbox/") + name, String("/trash/") + trashName);
}

void log(const char* format, ...) {
    char message[200];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    char stamp[24] = "no-clock";
    if (timekeeper::clockValid()) {
        struct tm t = timekeeper::localNow();
        strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &t);
    }
    Serial.printf("[%s] %s\n", stamp, message);

    if (!g_mounted) return;
    File f = SD_MMC.open("/log.txt", FILE_APPEND);
    if (f) {
        f.printf("[%s] %s\n", stamp, message);
        f.close();
    }
}

}  // namespace storage
