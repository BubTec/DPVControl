#include <stdio.h>
#include <unity.h>
#include "../src/storageLogic.h"

void test_storage_nothing_to_free_with_enough_space() {
  TEST_ASSERT_EQUAL_UINT32(0, storage::bytesToFree(917504, 500000, storage::kReserveBytes));
  TEST_ASSERT_EQUAL_UINT32(
      0, storage::bytesToFree(100000, 100000 - storage::kReserveBytes, storage::kReserveBytes));
}

void test_storage_full_file_system_needs_reserve() {
  // The scooter in the field: 224 of 224 blocks used
  TEST_ASSERT_EQUAL_UINT32(storage::kReserveBytes,
                           storage::bytesToFree(917504, 917504, storage::kReserveBytes));
  TEST_ASSERT_EQUAL_UINT32(
      1000,
      storage::bytesToFree(100000, 100000 - storage::kReserveBytes + 1000, storage::kReserveBytes));
}

void test_storage_used_above_total_is_full() {
  TEST_ASSERT_EQUAL_UINT32(storage::kReserveBytes,
                           storage::bytesToFree(1000, 2000, storage::kReserveBytes));
}

void test_storage_session_file_names() {
  TEST_ASSERT_TRUE(storage::isSessionFile("session_0001.bin"));
  TEST_ASSERT_TRUE(storage::isSessionFile("/datalog/session_0033.bin"));
  TEST_ASSERT_TRUE(storage::isSessionFile("session_0002-02.bin"));
  TEST_ASSERT_FALSE(storage::isSessionFile("runtime.txt"));
  TEST_ASSERT_FALSE(storage::isSessionFile("/trip_log.bin"));
  TEST_ASSERT_FALSE(storage::isSessionFile("session_.bin"));
  TEST_ASSERT_FALSE(storage::isSessionFile(nullptr));
}

static storage::SessionScan scan(const char* const names[], int count, const char* current) {
  storage::SessionScan result(current);
  for (int i = 0; i < count; i++) {
    result.add(names[i]);
  }
  return result;
}

void test_storage_oldest_session_is_chosen() {
  const char* names[] = {"session_0012.bin", "session_0003-02.bin", "session_0003.bin",
                         "session_0033.bin"};
  // Part 0 of session 3 was written before its split part 02
  TEST_ASSERT_EQUAL_STRING("session_0003.bin",
                           scan(names, 4, "/datalog/session_0033.bin").oldestDeletable());
  const char* rest[] = {"session_0012.bin", "session_0003-02.bin", "session_0033.bin"};
  TEST_ASSERT_EQUAL_STRING("session_0003-02.bin",
                           scan(rest, 3, "/datalog/session_0033.bin").oldestDeletable());
}

void test_storage_scan_has_no_file_limit() {
  // The old 100 entry list missed sessions beyond the first 100 directory entries
  storage::SessionScan result("session_0150.bin");
  char name[32];
  for (int i = 150; i >= 1; i--) {
    snprintf(name, sizeof(name), "session_%04d.bin", i);
    result.add(name);
  }
  TEST_ASSERT_EQUAL_STRING("session_0150.bin", result.newest());
  TEST_ASSERT_EQUAL_STRING("session_0001.bin", result.oldestDeletable());
}

void test_storage_session_order_key() {
  TEST_ASSERT_EQUAL_INT32(300, storage::sessionOrderKey("session_0003.bin"));
  TEST_ASSERT_EQUAL_INT32(302, storage::sessionOrderKey("/datalog/session_0003-02.bin"));
  TEST_ASSERT_TRUE(storage::sessionOrderKey("session_0099-12.bin") <
                   storage::sessionOrderKey("session_0100.bin"));
}

void test_storage_order_key_of_other_names_is_zero() {
  TEST_ASSERT_EQUAL_INT32(0, storage::sessionOrderKey("a.bin"));
  TEST_ASSERT_EQUAL_INT32(0, storage::sessionOrderKey(nullptr));
}

void test_storage_session_number_of_parts() {
  // Split parts keep the number of their session (was: next free number)
  TEST_ASSERT_EQUAL_INT(3, storage::sessionNumber("/datalog/session_0003.bin"));
  TEST_ASSERT_EQUAL_INT(3, storage::sessionNumber("/datalog/session_0003-02.bin"));
  TEST_ASSERT_EQUAL_INT(0, storage::sessionNumber(""));
  TEST_ASSERT_EQUAL_INT(0, storage::sessionNumber("/trip_log.bin"));
}

void test_storage_session_part_limit() {
  const size_t row = 80;
  TEST_ASSERT_FALSE(storage::sessionPartFull(0, row));
  TEST_ASSERT_FALSE(storage::sessionPartFull(storage::kMaxSessionPartBytes - row, row));
  TEST_ASSERT_TRUE(storage::sessionPartFull(storage::kMaxSessionPartBytes - row + 1, row));
}

void test_storage_session_part_fits_partition() {
  // The current part is never deleted: it must leave room for rotation in the 384 KiB partition
  const size_t partitionBytes = 384 * 1024;
  TEST_ASSERT_TRUE(storage::kMaxSessionPartBytes + storage::kReserveBytes < partitionBytes / 2);
}

void test_storage_parts_are_deleted_oldest_first() {
  const char* names[] = {"session_0007-01.bin", "session_0007.bin", "session_0007-02.bin"};
  TEST_ASSERT_EQUAL_STRING("session_0007.bin",
                           scan(names, 3, "/datalog/session_0007-02.bin").oldestDeletable());
  const char* rest[] = {"session_0007-01.bin", "session_0007-02.bin"};
  TEST_ASSERT_EQUAL_STRING("session_0007-01.bin",
                           scan(rest, 2, "/datalog/session_0007-02.bin").oldestDeletable());
}

void test_storage_heartbeat_row_every_minute() {
  // In standby nothing changes; the session end must still be visible in the log
  TEST_ASSERT_FALSE(storage::heartbeatDue(5000, 0));
  TEST_ASSERT_FALSE(storage::heartbeatDue(59999, 0));
  TEST_ASSERT_TRUE(storage::heartbeatDue(60000, 0));
  TEST_ASSERT_TRUE(storage::heartbeatDue(30000, 0xFFFFFFFFUL - 40000));  // millis() overflow
  TEST_ASSERT_FALSE(storage::heartbeatDue(10000, 0xFFFFFFFFUL - 40000));
}

static storage::SessionIndex sessionIndex;  // Static: too large for the test stack frame

static const storage::SessionSpan* findSpan(const char* name) {
  for (int i = 0; i < sessionIndex.count(); i++) {
    if (strcmp(sessionIndex.at(i).name, name) == 0)
      return &sessionIndex.at(i);
  }
  return nullptr;
}

void test_session_index_append_tracks_span() {
  sessionIndex.clear();
  sessionIndex.append("/datalog/session_0007.bin", 5000);
  sessionIndex.append("/datalog/session_0007.bin", 65000);
  sessionIndex.append("/datalog/session_0007.bin", 125000);
  const storage::SessionSpan* s = findSpan("session_0007.bin");
  TEST_ASSERT_NOT_NULL(s);
  TEST_ASSERT_EQUAL(5000, s->startMs);
  TEST_ASSERT_EQUAL(125000, s->endMs);
  TEST_ASSERT_EQUAL(3, s->rows);
}

void test_session_index_set_then_append() {
  sessionIndex.clear();
  sessionIndex.set("session_0005.bin", 12000, 4210000, 819);
  sessionIndex.set("session_0006.bin", 0, 0, 0);  // Empty file
  sessionIndex.append("session_0006.bin", 9000);
  TEST_ASSERT_EQUAL(2, sessionIndex.count());
  TEST_ASSERT_EQUAL(819, findSpan("session_0005.bin")->rows);
  TEST_ASSERT_EQUAL(9000, findSpan("session_0006.bin")->startMs);
  TEST_ASSERT_EQUAL(1, findSpan("session_0006.bin")->rows);
}

void test_session_index_remove_and_ignore_other_files() {
  sessionIndex.clear();
  sessionIndex.append("session_0001.bin", 1000);
  sessionIndex.append("session_0002.bin", 1000);
  sessionIndex.append("/trip_log.bin", 1000);
  TEST_ASSERT_EQUAL(2, sessionIndex.count());
  sessionIndex.remove("/datalog/session_0001.bin");
  sessionIndex.remove("session_0099.bin");  // Unknown: no effect
  TEST_ASSERT_EQUAL(1, sessionIndex.count());
  TEST_ASSERT_NULL(findSpan("session_0001.bin"));
  TEST_ASSERT_NOT_NULL(findSpan("session_0002.bin"));
}

void test_session_index_keeps_newest_when_full() {
  sessionIndex.clear();
  char name[32];
  for (int i = 1; i <= storage::SessionIndex::kMaxSessions + 5; i++) {
    snprintf(name, sizeof(name), "session_%04d.bin", i);
    sessionIndex.append(name, 1000);
  }
  TEST_ASSERT_EQUAL(storage::SessionIndex::kMaxSessions, sessionIndex.count());
  TEST_ASSERT_NULL(findSpan("session_0005.bin"));
  TEST_ASSERT_NOT_NULL(findSpan("session_0006.bin"));
  TEST_ASSERT_NOT_NULL(findSpan("session_0133.bin"));
  sessionIndex.append("session_0002.bin", 1000);  // Older than everything kept
  TEST_ASSERT_NULL(findSpan("session_0002.bin"));
}

void test_storage_current_session_is_never_deleted() {
  const char* names[] = {"session_0033.bin"};
  TEST_ASSERT_EQUAL_STRING("", scan(names, 1, "/datalog/session_0033.bin").oldestDeletable());
  const char* two[] = {"session_0001.bin", "session_0002.bin"};
  TEST_ASSERT_EQUAL_STRING("session_0002.bin", scan(two, 2, "session_0001.bin").oldestDeletable());
}

void test_storage_other_files_are_never_deleted() {
  const char* names[] = {"runtime.txt", "dpv_settings.json", "leak_alarm.txt"};
  TEST_ASSERT_EQUAL_STRING("", scan(names, 3, "session_0001.bin").oldestDeletable());
  TEST_ASSERT_EQUAL_STRING("", scan(names, 0, "session_0001.bin").oldestDeletable());
}

void test_storage_newest_session() {
  const char* names[] = {"session_0031.bin", "runtime.txt", "session_0032.bin",
                         "session_0031-02.bin"};
  TEST_ASSERT_EQUAL_STRING("session_0032.bin", scan(names, 4, nullptr).newest());
  const char* none[] = {"runtime.txt"};
  TEST_ASSERT_EQUAL_STRING("", scan(none, 1, nullptr).newest());
}

void test_storage_uptime_continues_after_last_logged_row() {
  // Session 0006 logged up to 65420 s, runtime.txt still said 65186 s
  TEST_ASSERT_EQUAL_UINT32(65420, storage::recoveredUptime(65186, 65420));
}

void test_storage_uptime_keeps_newer_saved_value() {
  TEST_ASSERT_EQUAL_UINT32(91228, storage::recoveredUptime(91228, 81663));
  TEST_ASSERT_EQUAL_UINT32(500, storage::recoveredUptime(500, 0));  // No session yet
}

void test_storage_uptime_ignores_corrupted_row() {
  TEST_ASSERT_EQUAL_UINT32(1000, storage::recoveredUptime(1000, 0xFFFFFFFFUL));
}

void runStorageTests() {
  RUN_TEST(test_storage_newest_session);
  RUN_TEST(test_storage_uptime_continues_after_last_logged_row);
  RUN_TEST(test_storage_uptime_keeps_newer_saved_value);
  RUN_TEST(test_storage_uptime_ignores_corrupted_row);
  RUN_TEST(test_storage_nothing_to_free_with_enough_space);
  RUN_TEST(test_storage_full_file_system_needs_reserve);
  RUN_TEST(test_storage_used_above_total_is_full);
  RUN_TEST(test_storage_session_file_names);
  RUN_TEST(test_storage_oldest_session_is_chosen);
  RUN_TEST(test_storage_scan_has_no_file_limit);
  RUN_TEST(test_storage_session_order_key);
  RUN_TEST(test_storage_order_key_of_other_names_is_zero);
  RUN_TEST(test_storage_session_number_of_parts);
  RUN_TEST(test_storage_session_part_limit);
  RUN_TEST(test_storage_session_part_fits_partition);
  RUN_TEST(test_storage_parts_are_deleted_oldest_first);
  RUN_TEST(test_storage_heartbeat_row_every_minute);
  RUN_TEST(test_session_index_append_tracks_span);
  RUN_TEST(test_session_index_set_then_append);
  RUN_TEST(test_session_index_remove_and_ignore_other_files);
  RUN_TEST(test_session_index_keeps_newest_when_full);
  RUN_TEST(test_storage_current_session_is_never_deleted);
  RUN_TEST(test_storage_other_files_are_never_deleted);
}
