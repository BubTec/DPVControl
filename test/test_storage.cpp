#include <unity.h>
#include "../src/storageLogic.h"

void test_storage_nothing_to_free_with_enough_space() {
  TEST_ASSERT_EQUAL_UINT32(0, storage::bytesToFree(917504, 500000, storage::kReserveBytes));
  TEST_ASSERT_EQUAL_UINT32(0, storage::bytesToFree(100000, 100000 - storage::kReserveBytes,
                                                   storage::kReserveBytes));
}

void test_storage_full_file_system_needs_reserve() {
  // The scooter in the field: 224 of 224 blocks used
  TEST_ASSERT_EQUAL_UINT32(storage::kReserveBytes,
                           storage::bytesToFree(917504, 917504, storage::kReserveBytes));
  TEST_ASSERT_EQUAL_UINT32(1000, storage::bytesToFree(100000, 100000 - storage::kReserveBytes + 1000,
                                                      storage::kReserveBytes));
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

void test_storage_oldest_session_is_chosen() {
  const char* names[] = {"session_0012.bin", "session_0003-02.bin", "session_0003.bin",
                         "session_0033.bin"};
  // Part 0 of session 3 was written before its split part 02
  TEST_ASSERT_EQUAL_INT(2, storage::oldestDeletableSession(names, 4, "/datalog/session_0033.bin"));
  const char* rest[] = {"session_0012.bin", "session_0003-02.bin", "session_0033.bin"};
  TEST_ASSERT_EQUAL_INT(1, storage::oldestDeletableSession(rest, 3, "/datalog/session_0033.bin"));
}

void test_storage_session_order_key() {
  TEST_ASSERT_EQUAL_INT32(300, storage::sessionOrderKey("session_0003.bin"));
  TEST_ASSERT_EQUAL_INT32(302, storage::sessionOrderKey("/datalog/session_0003-02.bin"));
  TEST_ASSERT_TRUE(storage::sessionOrderKey("session_0099-12.bin") <
                   storage::sessionOrderKey("session_0100.bin"));
}

void test_storage_current_session_is_never_deleted() {
  const char* names[] = {"session_0033.bin"};
  TEST_ASSERT_EQUAL_INT(-1, storage::oldestDeletableSession(names, 1, "/datalog/session_0033.bin"));
  const char* two[] = {"session_0001.bin", "session_0002.bin"};
  TEST_ASSERT_EQUAL_INT(1, storage::oldestDeletableSession(two, 2, "session_0001.bin"));
}

void test_storage_other_files_are_never_deleted() {
  const char* names[] = {"runtime.txt", "dpv_settings.json", "leak_alarm.txt"};
  TEST_ASSERT_EQUAL_INT(-1, storage::oldestDeletableSession(names, 3, "session_0001.bin"));
  TEST_ASSERT_EQUAL_INT(-1, storage::oldestDeletableSession(names, 0, "session_0001.bin"));
}

void test_storage_newest_session() {
  const char* names[] = {"session_0031.bin", "runtime.txt", "session_0032.bin",
                         "session_0031-02.bin"};
  TEST_ASSERT_EQUAL_INT(2, storage::newestSession(names, 4));
  const char* none[] = {"runtime.txt"};
  TEST_ASSERT_EQUAL_INT(-1, storage::newestSession(none, 1));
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
  RUN_TEST(test_storage_session_order_key);
  RUN_TEST(test_storage_current_session_is_never_deleted);
  RUN_TEST(test_storage_other_files_are_never_deleted);
}
