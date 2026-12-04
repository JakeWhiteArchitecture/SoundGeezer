#include "recorder.h"

#include "audio_io.h"
#include "sg_core.h"
#include "storage.h"
#include "timekeeper.h"

namespace {

const size_t kChunkBytes = 8192;               // written to the card in pieces this big
const uint32_t kHeaderRefreshMs = 10000;       // keep the header honest every 10 s
const uint64_t kMinFreeBytes = 4 * 1024 * 1024;  // stop before the card is truly full

bool g_recording = false;
recorder::Kind g_kind = recorder::Kind::Todo;
char g_name[sg::kMaxName] = "";
File g_file;
uint32_t g_dataBytes = 0;      // audio bytes written to the card so far
uint32_t g_startedMs = 0;
uint32_t g_lastHeaderMs = 0;
uint32_t g_lastSpaceCheckMs = 0;
uint8_t g_chunk[kChunkBytes];

String recordingPath() { return String("/recording/") + g_name; }

void writeHeader() {
    uint8_t header[sg::kWavHeaderSize];
    sg::writeWavHeader(header, g_dataBytes);
    g_file.seek(0);
    g_file.write(header, sizeof(header));
    g_file.seek(sg::kWavHeaderSize + g_dataBytes);
    g_file.flush();
}

// The file is only created once there is enough audio to be worth keeping, so
// an accidental tap never puts anything on the card (and nothing needs deleting).
bool openFileIfReady() {
    if (g_file) return true;
    size_t needed = (g_kind == recorder::Kind::Todo) ? sg::kMinTodoBytes : 1;
    if (audio_io::ring().available() < needed) return true;  // not yet - that is fine

    g_file = storage::card().open(recordingPath(), FILE_WRITE);
    if (!g_file) return false;
    g_dataBytes = 0;
    writeHeader();
    g_lastHeaderMs = millis();
    return true;
}

// Move whatever is waiting in the buffer onto the card.
bool drainRing() {
    while (g_file && audio_io::ring().available() >= 2) {
        size_t got = audio_io::ring().read(g_chunk, kChunkBytes) & ~static_cast<size_t>(1);
        if (got == 0) break;
        if (g_file.write(g_chunk, got) != got) return false;
        g_dataBytes += got;
        if (got < kChunkBytes) break;
    }
    return true;
}

}  // namespace

namespace recorder {

bool start(Kind kind) {
    if (g_recording || !storage::mounted()) return false;
    if (!storage::ensureFreeBytes(kMinFreeBytes)) return false;  // card full

    g_kind = kind;
    struct tm now = timekeeper::localNow();
    sg::formatRecordingName(g_name, sizeof(g_name), kind == Kind::Long, timekeeper::clockValid(), now,
                            timekeeper::bootCount(), millis());

    audio_io::ring().clear();
    g_dataBytes = 0;
    g_startedMs = g_lastSpaceCheckMs = millis();
    g_recording = true;
    audio_io::setCapturing(true);
    return true;
}

bool service() {
    if (!g_recording) return true;

    if (!openFileIfReady() || !drainRing()) {
        storage::log("write error while recording %s", g_name);
        stop();
        return false;
    }

    uint32_t now = millis();
    if (g_file && now - g_lastHeaderMs >= kHeaderRefreshMs) {
        writeHeader();
        g_lastHeaderMs = now;
    }
    if (now - g_lastSpaceCheckMs >= 30000) {
        g_lastSpaceCheckMs = now;
        if (!storage::ensureFreeBytes(kMinFreeBytes)) {
            storage::log("card full: stopping %s", g_name);
            stop();
            return false;
        }
    }
    return true;
}

StopResult stop() {
    if (!g_recording) return StopResult::Failed;
    audio_io::setCapturing(false);
    g_recording = false;

    if (!g_file) {
        // No file yet. A to-do under 1 second (or a long recording with no
        // audio at all) is dropped here, before anything touches the card.
        size_t needed = (g_kind == Kind::Todo) ? sg::kMinTodoBytes : 2;
        if (audio_io::ring().available() < needed) {
            audio_io::ring().clear();
            return StopResult::TooShort;
        }
        if (!openFileIfReady() || !g_file) return StopResult::Failed;
    }

    bool ok = drainRing();
    writeHeader();
    g_file.close();
    if (audio_io::ring().droppedBytes() > 0) {
        storage::log("%s: %u bytes of audio were lost to a slow card", g_name,
                     static_cast<unsigned>(audio_io::ring().droppedBytes()));
    }

    // Even if the last write failed, the file is kept and queued.
    bool moved = storage::moveToOutbox(g_name);
    storage::log("recorded %s (%us)", g_name, static_cast<unsigned>(sg::secondsForDataBytes(g_dataBytes)));
    return (ok && moved) ? StopResult::Saved : StopResult::Failed;
}

bool isRecording() { return g_recording; }
Kind kind() { return g_kind; }
uint32_t elapsedSeconds() { return g_recording ? (millis() - g_startedMs) / 1000 : 0; }
const char* fileName() { return g_name; }

}  // namespace recorder
