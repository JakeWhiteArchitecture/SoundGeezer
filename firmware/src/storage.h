// The SD card: folders, moving files between them, and the trash
// (requirements 5.3, 5.4, 6.3, 6.4).
//
// HARD RULES kept by this file:
//   * the ONLY function that deletes anything is purgeTrashFile(), and it
//     refuses any path that is not inside /trash/
//   * moveToTrash() is only called by sync.cpp after the server's hash matched
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <vector>

namespace storage {

// What begin() found.
enum class CardState {
    Ok,           // mounted and ready
    NotFound,     // nothing answers: no card, or it is not pushed fully in
    WrongFormat,  // a card answers but cannot be read: it needs formatting as FAT32
};

// Mount the card and make the folders.  False = no usable card; cardState()
// says why.  Safe to call again later (for a card put in after start-up).
bool begin();
bool mounted();
CardState cardState();
fs::FS& card();

// Crash repair: fix the header of anything left in /recording/ and queue it.
// Returns how many files were rescued.
int recoverRecordings();

// Delete trash older than `trashHours`.  Does nothing if the clock is not valid.
int purgeExpiredTrash(bool clockValid, int64_t nowUnix, int trashHours);

// Card full: delete the single oldest trash file.  False if trash is empty.
bool purgeOldestTrash();

// Free space, making room from the trash if needed.  False = card is full.
bool ensureFreeBytes(uint64_t needed);
uint64_t freeBytes();

// File names (not paths) waiting in /outbox/, oldest first.
std::vector<String> listOutbox();
int outboxCount();

// /recording/<name>  ->  /outbox/<name>
bool moveToOutbox(const char* name);

// /outbox/<name>  ->  /trash/<unix-time>__<name>.  Only after a hash match!
bool moveToTrash(const char* name, int64_t nowUnix);

// Add a line to /log.txt (and the serial port).
void log(const char* format, ...) __attribute__((format(printf, 1, 2)));

}  // namespace storage
