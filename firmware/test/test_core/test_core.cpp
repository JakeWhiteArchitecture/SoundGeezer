// Tests for the hardware-free logic in lib/sg_core.
// Each test names the requirement (or acceptance test) it protects.

#include <unity.h>

#include "sg_core.h"

void setUp(void) {}
void tearDown(void) {}

static const char* HASH_A = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const char* HASH_B = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";

// ---------------------------------------------------------------- WAV (5.2, 5.4)

void test_wav_header_layout() {
    uint8_t h[sg::kWavHeaderSize];
    sg::writeWavHeader(h, 32000);  // one second
    TEST_ASSERT_EQUAL_MEMORY("RIFF", h, 4);
    TEST_ASSERT_EQUAL_MEMORY("WAVEfmt ", h + 8, 8);
    TEST_ASSERT_EQUAL_MEMORY("data", h + 36, 4);
    TEST_ASSERT_EQUAL(32036, h[4] | (h[5] << 8) | (h[6] << 16));  // RIFF size = 36 + data
    TEST_ASSERT_EQUAL(1, h[22]);                                   // mono
    TEST_ASSERT_EQUAL(16000, h[24] | (h[25] << 8));                // sample rate
    TEST_ASSERT_EQUAL(32000, h[28] | (h[29] << 8));                // bytes per second
    TEST_ASSERT_EQUAL(16, h[34]);                                  // bits
    TEST_ASSERT_EQUAL(32000, h[40] | (h[41] << 8));                // data size
}

void test_wav_repair_sizes_from_file_length() {  // acceptance test 5
    TEST_ASSERT_EQUAL(0, sg::wavDataBytesForFileSize(0));
    TEST_ASSERT_EQUAL(0, sg::wavDataBytesForFileSize(44));
    TEST_ASSERT_EQUAL(1000, sg::wavDataBytesForFileSize(1044));
    TEST_ASSERT_EQUAL(1000, sg::wavDataBytesForFileSize(1045));  // half a sample is dropped
    // ~115 MB per hour, as the requirements say
    TEST_ASSERT_EQUAL(3600, sg::secondsForDataBytes(sg::wavDataBytesForFileSize(44 + 115200000ull)));
}

void test_one_second_minimum_for_todos() { TEST_ASSERT_EQUAL(32000, sg::kMinTodoBytes); }

void test_take_one_channel_of_the_microphone() {
    int16_t stereo[] = {100, 300, -200, -400, 32767, 1, -32768, -1};
    int16_t mono[4];
    sg::takeChannel(stereo, mono, 4, 0);  // left
    TEST_ASSERT_EQUAL(100, mono[0]);
    TEST_ASSERT_EQUAL(-200, mono[1]);
    TEST_ASSERT_EQUAL(32767, mono[2]);
    TEST_ASSERT_EQUAL(-32768, mono[3]);
    TEST_ASSERT_EQUAL(32767, sg::peakLevel(mono, 4));
    sg::takeChannel(stereo, mono, 4, 1);  // right
    TEST_ASSERT_EQUAL(300, mono[0]);
    TEST_ASSERT_EQUAL(-1, mono[3]);
}

// ---------------------------------------------------------------- names (5.3)

void test_recording_names() {
    struct tm t = {};
    t.tm_year = 126; t.tm_mon = 11; t.tm_mday = 1; t.tm_hour = 14; t.tm_min = 32; t.tm_sec = 10;
    char name[sg::kMaxName];

    sg::formatRecordingName(name, sizeof(name), false, true, t, 7, 1234);
    TEST_ASSERT_EQUAL_STRING("TODO_20261201_143210.wav", name);
    TEST_ASSERT_EQUAL_STRING("todo", sg::recordedTypeFor(name));

    sg::formatRecordingName(name, sizeof(name), true, true, t, 7, 1234);
    TEST_ASSERT_EQUAL_STRING("MEET_20261201_143210.wav", name);
    TEST_ASSERT_EQUAL_STRING("meeting", sg::recordedTypeFor(name));
}

void test_noclock_names() {  // acceptance test 6
    struct tm t = {};
    char name[sg::kMaxName];
    sg::formatRecordingName(name, sizeof(name), false, false, t, 12, 48211);
    TEST_ASSERT_EQUAL_STRING("TODO_NOCLOCK_12_48211.wav", name);
}

void test_oldest_first_ignores_the_prefix() {
    // A meeting at 10:00 is older than a to-do at 09:00 the next day.
    TEST_ASSERT_TRUE(strcmp(sg::sortKey("MEET_20261201_100000.wav"), sg::sortKey("TODO_20261202_090000.wav")) < 0);
    TEST_ASSERT_TRUE(strcmp(sg::sortKey("TODO_20261201_090000.wav"), sg::sortKey("MEET_20261201_100000.wav")) < 0);
}

void test_trash_names_carry_the_move_time() {  // 6.3
    char name[sg::kMaxName + 16];
    sg::formatTrashName(name, sizeof(name), 1796382592, "TODO_20261201_143210.wav");
    TEST_ASSERT_EQUAL_STRING("1796382592__TODO_20261201_143210.wav", name);

    int64_t moved = 0;
    TEST_ASSERT_TRUE(sg::parseTrashMoveTime(name, &moved));
    TEST_ASSERT_EQUAL(1796382592, moved);

    TEST_ASSERT_FALSE(sg::parseTrashMoveTime("TODO_20261201_143210.wav", &moved));
    TEST_ASSERT_FALSE(sg::parseTrashMoveTime("123_TODO.wav", &moved));
    TEST_ASSERT_FALSE(sg::parseTrashMoveTime("123__", &moved));
    TEST_ASSERT_FALSE(sg::parseTrashMoveTime("", &moved));
}

// ---------------------------------------------------------------- hard rules (6.2, 6.4)

void test_only_an_exact_hash_match_confirms() {  // acceptance tests 1 and 3
    TEST_ASSERT_TRUE(sg::uploadConfirmed(200, "stored", HASH_A, HASH_A));
    TEST_ASSERT_FALSE(sg::uploadConfirmed(200, "stored", HASH_A, HASH_B));   // tampered / wrong
    TEST_ASSERT_FALSE(sg::uploadConfirmed(422, "stored", HASH_A, HASH_A));   // server said no
    TEST_ASSERT_FALSE(sg::uploadConfirmed(200, "hash_mismatch", HASH_A, HASH_A));
    TEST_ASSERT_FALSE(sg::uploadConfirmed(200, nullptr, HASH_A, HASH_A));
    TEST_ASSERT_FALSE(sg::uploadConfirmed(200, "stored", HASH_A, nullptr));
    TEST_ASSERT_FALSE(sg::uploadConfirmed(200, "stored", HASH_A, ""));
    TEST_ASSERT_FALSE(sg::uploadConfirmed(200, "stored", "abc", "abc"));     // not real hashes
    TEST_ASSERT_FALSE(sg::uploadConfirmed(-1, "stored", HASH_A, HASH_A));    // timeout
}

void test_trash_purge_after_24_hours() {  // acceptance test 4
    const int64_t moved = 1796382592;
    TEST_ASSERT_FALSE(sg::trashExpired(true, moved + 23 * 3600, moved, 24));
    TEST_ASSERT_TRUE(sg::trashExpired(true, moved + 24 * 3600, moved, 24));
    TEST_ASSERT_TRUE(sg::trashExpired(true, moved + 48 * 3600, moved, 24));
}

void test_no_purge_while_clock_is_invalid() {  // acceptance test 6
    TEST_ASSERT_FALSE(sg::trashExpired(false, 1796382592 + 99 * 3600, 1796382592, 24));
    // After a flat battery the clock restarts near 1970: must not look "old".
    TEST_ASSERT_FALSE(sg::trashExpired(true, 5000, 1796382592, 24));
}

void test_only_trash_paths_may_be_deleted() {  // 6.4
    TEST_ASSERT_TRUE(sg::pathIsInTrash("/trash/1796382592__TODO_20261201_143210.wav"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash("/outbox/TODO_20261201_143210.wav"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash("/recording/TODO_20261201_143210.wav"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash("/trash/../outbox/TODO_20261201_143210.wav"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash("/trash/"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash("/trashy/file.wav"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash("/config.json"));
    TEST_ASSERT_FALSE(sg::pathIsInTrash(nullptr));
}

// ---------------------------------------------------------------- schedule (6.1)

void test_parse_times() {
    TEST_ASSERT_EQUAL(720, sg::parseHHMM("12:00"));
    TEST_ASSERT_EQUAL(0, sg::parseHHMM("00:00"));
    TEST_ASSERT_EQUAL(1439, sg::parseHHMM("23:59"));
    TEST_ASSERT_EQUAL(425, sg::parseHHMM("7:05"));
    TEST_ASSERT_EQUAL(-1, sg::parseHHMM("24:00"));
    TEST_ASSERT_EQUAL(-1, sg::parseHHMM("12:60"));
    TEST_ASSERT_EQUAL(-1, sg::parseHHMM("noon"));
    TEST_ASSERT_EQUAL(-1, sg::parseHHMM("12"));
    TEST_ASSERT_EQUAL(-1, sg::parseHHMM(nullptr));
}

void test_seconds_until_next_sync() {
    const int times[] = {720, 0};  // 12:00 and 00:00
    TEST_ASSERT_EQUAL(2 * 3600, sg::secondsUntilNextSync(10 * 3600, times, 2));          // 10:00 -> 12:00
    TEST_ASSERT_EQUAL(11 * 3600, sg::secondsUntilNextSync(13 * 3600, times, 2));         // 13:00 -> 00:00
    TEST_ASSERT_EQUAL(12 * 3600 + 60, sg::secondsUntilNextSync(23 * 3600 + 59 * 60, times, 2));  // 23:59 is "now": -> 12:00
    TEST_ASSERT_EQUAL(12 * 3600, sg::secondsUntilNextSync(12 * 3600, times, 2));         // at 12:00 -> 00:00
    TEST_ASSERT_EQUAL(12 * 3600 + 30, sg::secondsUntilNextSync(12 * 3600 - 30, times, 2));  // woke 30s early
    TEST_ASSERT_EQUAL(sg::kSecondsPerDay, sg::secondsUntilNextSync(100, times, 0));      // no times set
}

void test_retries_every_30_minutes_for_2_hours() {  // acceptance test 7
    // 12:00 fails -> 12:30, 13:00, 13:30, 14:00 -> then give up until 00:00.
    TEST_ASSERT_EQUAL(1800, sg::retryDelaySeconds(0, 30, 120));
    TEST_ASSERT_EQUAL(1800, sg::retryDelaySeconds(1, 30, 120));
    TEST_ASSERT_EQUAL(1800, sg::retryDelaySeconds(2, 30, 120));
    TEST_ASSERT_EQUAL(1800, sg::retryDelaySeconds(3, 30, 120));
    TEST_ASSERT_EQUAL(-1, sg::retryDelaySeconds(4, 30, 120));
    TEST_ASSERT_EQUAL(-1, sg::retryDelaySeconds(0, 0, 120));
}

void test_quiet_hours_cross_midnight() {
    const int start = 22 * 60, end = 7 * 60;
    TEST_ASSERT_TRUE(sg::inQuietHours(23 * 60, start, end));
    TEST_ASSERT_TRUE(sg::inQuietHours(3 * 60, start, end));
    TEST_ASSERT_TRUE(sg::inQuietHours(22 * 60, start, end));
    TEST_ASSERT_FALSE(sg::inQuietHours(7 * 60, start, end));
    TEST_ASSERT_FALSE(sg::inQuietHours(12 * 60, start, end));
    TEST_ASSERT_FALSE(sg::inQuietHours(12 * 60, -1, -1));  // switched off
    TEST_ASSERT_EQUAL(8 * 3600, sg::secondsUntilQuietEnds(23 * 3600, start, end));
    TEST_ASSERT_EQUAL(0, sg::secondsUntilQuietEnds(12 * 3600, start, end));
}

// ---------------------------------------------------------------- reminders (6.6)

static sg::ReminderList oneReminder(int64_t due) {
    sg::ReminderList list;
    list.count = 1;
    memset(&list.items[0], 0, sizeof(sg::Reminder));
    strcpy(list.items[0].id, "TODO_20261201_143210");
    strcpy(list.items[0].title, "Chase the engineer");
    list.items[0].dueUnix = due;
    return list;
}

void test_chirrup_once_when_deadline_passes() {  // acceptance test 19
    const int QS = 22 * 60, QE = 7 * 60, noon = 12 * 60;
    sg::ReminderList list = oneReminder(1000);

    TEST_ASSERT_EQUAL(-1, sg::nextToChirp(list, true, 999, noon, QS, QE));  // not due yet
    TEST_ASSERT_EQUAL(0, sg::nextToChirp(list, true, 1000, noon, QS, QE));  // due: chirrup
    list.items[0].chirped = true;
    TEST_ASSERT_EQUAL(-1, sg::nextToChirp(list, true, 5000, noon, QS, QE)); // only once
    TEST_ASSERT_EQUAL(1, sg::countOverdue(list, true, 5000));               // still shown as overdue
}

void test_no_chirrup_in_quiet_hours_or_without_clock() {  // acceptance tests 21, 22
    const int QS = 22 * 60, QE = 7 * 60;
    sg::ReminderList list = oneReminder(1000);
    TEST_ASSERT_EQUAL(-1, sg::nextToChirp(list, true, 2000, 23 * 60, QS, QE));
    TEST_ASSERT_EQUAL(0, sg::nextToChirp(list, true, 2000, 7 * 60, QS, QE));
    TEST_ASSERT_EQUAL(-1, sg::nextToChirp(list, false, 2000, 12 * 60, QS, QE));
    TEST_ASSERT_EQUAL(0, sg::countOverdue(list, false, 2000));
}

void test_wake_time_for_next_chirrup() {
    const int QS = 22 * 60, QE = 7 * 60;
    const int64_t now = 1000000;
    // Due in 2 hours, it is 10:00 now -> wake in 2 hours.
    sg::ReminderList list = oneReminder(now + 7200);
    TEST_ASSERT_EQUAL(7200, sg::secondsUntilNextChirp(list, true, now, 10 * 3600, QS, QE));
    // Due in 2 hours but it is 21:00 now -> 23:00 is quiet -> wake at 07:00 (10 hours).
    TEST_ASSERT_EQUAL(10 * 3600, sg::secondsUntilNextChirp(list, true, now, 21 * 3600, QS, QE));
    // Already overdue, daytime -> now.
    list = oneReminder(now - 50);
    TEST_ASSERT_EQUAL(0, sg::secondsUntilNextChirp(list, true, now, 10 * 3600, QS, QE));
    // Nothing left to chirrup, or no clock -> no wake needed.
    list.items[0].chirped = true;
    TEST_ASSERT_EQUAL(-1, sg::secondsUntilNextChirp(list, true, now, 10 * 3600, QS, QE));
    TEST_ASSERT_EQUAL(-1, sg::secondsUntilNextChirp(oneReminder(now), false, now, 10 * 3600, QS, QE));
}

void test_fresh_list_remembers_what_already_chirruped() {  // acceptance test 20
    sg::ReminderList old = oneReminder(1000);
    old.items[0].chirped = true;

    sg::ReminderList same = oneReminder(1000);
    sg::carryOverChirped(old, same);
    TEST_ASSERT_TRUE(same.items[0].chirped);

    sg::ReminderList moved = oneReminder(9000);  // deadline was changed: chirrup again
    sg::carryOverChirped(old, moved);
    TEST_ASSERT_FALSE(moved.items[0].chirped);

    sg::ReminderList empty;  // task done or removed: nothing left
    sg::carryOverChirped(old, empty);
    TEST_ASSERT_EQUAL(0, sg::countOverdue(empty, true, 99999));
}

void test_overdue_wording() {
    char text[24];
    sg::formatOverdue(text, sizeof(text), 1000, 1030);
    TEST_ASSERT_EQUAL_STRING("due now", text);
    sg::formatOverdue(text, sizeof(text), 1000, 1000 + 45 * 60);
    TEST_ASSERT_EQUAL_STRING("due 45m ago", text);
    sg::formatOverdue(text, sizeof(text), 1000, 1000 + 2 * 3600);
    TEST_ASSERT_EQUAL_STRING("due 2h ago", text);
    sg::formatOverdue(text, sizeof(text), 1000, 1000 + 3 * 86400);
    TEST_ASSERT_EQUAL_STRING("due 3d ago", text);
}

// ---------------------------------------------------------------- ring buffer (5.2)

void test_ring_buffer_keeps_audio_in_order() {
    static uint8_t storage[16];
    sg::RingBuffer ring;
    ring.begin(storage, sizeof(storage));
    TEST_ASSERT_EQUAL(15, ring.capacity());

    uint8_t in[10], out[10];
    for (int round = 0; round < 20; round++) {  // wraps around many times
        for (int i = 0; i < 10; i++) in[i] = static_cast<uint8_t>(round * 10 + i);
        TEST_ASSERT_TRUE(ring.write(in, 10));
        TEST_ASSERT_EQUAL(10, ring.available());
        TEST_ASSERT_EQUAL(10, ring.read(out, 10));
        TEST_ASSERT_EQUAL_MEMORY(in, out, 10);
    }
    TEST_ASSERT_EQUAL(0, ring.droppedBytes());
}

void test_ring_buffer_refuses_whole_block_when_full() {
    static uint8_t storage[16];
    sg::RingBuffer ring;
    ring.begin(storage, sizeof(storage));
    uint8_t block[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    TEST_ASSERT_TRUE(ring.write(block, 10));
    TEST_ASSERT_FALSE(ring.write(block, 10));  // only 5 free: nothing is added
    TEST_ASSERT_EQUAL(10, ring.available());
    TEST_ASSERT_EQUAL(10, ring.droppedBytes());
    uint8_t out[16];
    TEST_ASSERT_EQUAL(10, ring.read(out, 16));
    TEST_ASSERT_EQUAL_MEMORY(block, out, 10);
}

// ----------------------------------------------------------------

// ---------------------------------------------------------------- clock chip (6.5)

void test_clock_chip_numbers() {
    TEST_ASSERT_EQUAL(0x59, sg::toBcd(59));
    TEST_ASSERT_EQUAL(59, sg::fromBcd(0x59));
    TEST_ASSERT_EQUAL(0, sg::unixFromRtc(sg::RtcTime{1970, 1, 1, 0, 0, 0}));
    // 4 December 2026, 15:30:45 UTC
    sg::RtcTime t{2026, 12, 4, 15, 30, 45};
    TEST_ASSERT_EQUAL_INT64(1796398245, sg::unixFromRtc(t));
    sg::RtcTime back = sg::rtcFromUnix(1796398245);
    TEST_ASSERT_EQUAL(2026, back.year);
    TEST_ASSERT_EQUAL(12, back.month);
    TEST_ASSERT_EQUAL(4, back.day);
    TEST_ASSERT_EQUAL(15, back.hour);
    TEST_ASSERT_EQUAL(30, back.minute);
    TEST_ASSERT_EQUAL(45, back.second);
    TEST_ASSERT_EQUAL(5, sg::weekdayFromUnix(1796398245));  // a Friday
    // leap day
    back = sg::rtcFromUnix(sg::unixFromRtc(sg::RtcTime{2028, 2, 29, 23, 59, 59}));
    TEST_ASSERT_EQUAL(2, back.month);
    TEST_ASSERT_EQUAL(29, back.day);
}

void test_clock_chip_round_trip() {
    uint8_t reg[sg::kPcf85063TimeBytes];
    sg::encodePcf85063(1796398245, reg);
    TEST_ASSERT_EQUAL(0x45, reg[0]);  // seconds, "stopped" flag clear
    TEST_ASSERT_EQUAL(0x30, reg[1]);
    TEST_ASSERT_EQUAL(0x15, reg[2]);
    TEST_ASSERT_EQUAL(0x04, reg[3]);
    TEST_ASSERT_EQUAL(5, reg[4]);
    TEST_ASSERT_EQUAL(0x12, reg[5]);
    TEST_ASSERT_EQUAL(0x26, reg[6]);
    sg::RtcTime t;
    TEST_ASSERT_TRUE(sg::decodePcf85063(reg, &t));
    TEST_ASSERT_EQUAL_INT64(1796398245, sg::unixFromRtc(t));
}

void test_clock_chip_that_lost_power_is_not_trusted() {  // acceptance test 9
    uint8_t reg[sg::kPcf85063TimeBytes];
    sg::encodePcf85063(1796398245, reg);
    sg::RtcTime t;
    reg[0] |= 0x80;  // the chip's "my clock stopped" flag
    TEST_ASSERT_FALSE(sg::decodePcf85063(reg, &t));
    reg[0] &= 0x7F;
    reg[5] = 0x13;  // month 13: rubbish
    TEST_ASSERT_FALSE(sg::decodePcf85063(reg, &t));
}

// ---------------------------------------------------------------- two buttons (5.1)

void test_single_click_waits_to_be_sure() {
    sg::ClickCounter c;
    TEST_ASSERT_EQUAL(0, c.poll(0, false));
    c.onClick(1000);
    TEST_ASSERT_EQUAL(0, c.poll(1100, false));  // might still become a double click
    TEST_ASSERT_EQUAL(0, c.poll(1399, false));
    TEST_ASSERT_EQUAL(1, c.poll(1400, false));
    TEST_ASSERT_EQUAL(0, c.poll(1500, false));  // reported once only
}

void test_double_click() {
    sg::ClickCounter c;
    c.onClick(1000);
    TEST_ASSERT_EQUAL(0, c.poll(1200, true));   // second press is down
    TEST_ASSERT_EQUAL(0, c.poll(1600, true));   // still down: keep waiting
    c.onClick(1650);
    TEST_ASSERT_EQUAL(2, c.poll(1651, false));
    TEST_ASSERT_EQUAL(0, c.poll(3000, false));
}

void test_clicks_can_be_thrown_away() {
    sg::ClickCounter c;
    c.onClick(1000);
    c.reset();  // e.g. the click only dismissed a message
    TEST_ASSERT_EQUAL(0, c.poll(5000, false));
}

int runAllTests() {
    UNITY_BEGIN();
    RUN_TEST(test_wav_header_layout);
    RUN_TEST(test_wav_repair_sizes_from_file_length);
    RUN_TEST(test_one_second_minimum_for_todos);
    RUN_TEST(test_take_one_channel_of_the_microphone);
    RUN_TEST(test_recording_names);
    RUN_TEST(test_noclock_names);
    RUN_TEST(test_oldest_first_ignores_the_prefix);
    RUN_TEST(test_trash_names_carry_the_move_time);
    RUN_TEST(test_only_an_exact_hash_match_confirms);
    RUN_TEST(test_trash_purge_after_24_hours);
    RUN_TEST(test_no_purge_while_clock_is_invalid);
    RUN_TEST(test_only_trash_paths_may_be_deleted);
    RUN_TEST(test_parse_times);
    RUN_TEST(test_seconds_until_next_sync);
    RUN_TEST(test_retries_every_30_minutes_for_2_hours);
    RUN_TEST(test_quiet_hours_cross_midnight);
    RUN_TEST(test_chirrup_once_when_deadline_passes);
    RUN_TEST(test_no_chirrup_in_quiet_hours_or_without_clock);
    RUN_TEST(test_wake_time_for_next_chirrup);
    RUN_TEST(test_fresh_list_remembers_what_already_chirruped);
    RUN_TEST(test_overdue_wording);
    RUN_TEST(test_ring_buffer_keeps_audio_in_order);
    RUN_TEST(test_ring_buffer_refuses_whole_block_when_full);
    RUN_TEST(test_clock_chip_numbers);
    RUN_TEST(test_clock_chip_round_trip);
    RUN_TEST(test_clock_chip_that_lost_power_is_not_trusted);
    RUN_TEST(test_single_click_waits_to_be_sure);
    RUN_TEST(test_double_click);
    RUN_TEST(test_clicks_can_be_thrown_away);
    return UNITY_END();
}

int main(int, char**) { return runAllTests(); }
