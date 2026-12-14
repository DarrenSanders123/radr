#include <unity.h>

#include "utils/passkeyEntry.h"

void test_starts_at_zero_on_the_first_digit() {
    PasskeyEntry entry;
    TEST_ASSERT_EQUAL(0, entry.cursor());
    TEST_ASSERT_FALSE(entry.complete());
    TEST_ASSERT_EQUAL_UINT32(0, entry.value());
}

void test_types_a_code() {
    PasskeyEntry entry;
    const int code[] = {0, 4, 7, 1, 9, 2};
    for (int i = 0; i < PasskeyEntry::kDigits; ++i) {
        entry.setDigit(code[i]);
        const bool done = entry.next();
        TEST_ASSERT_EQUAL(i == PasskeyEntry::kDigits - 1, done);
    }
    TEST_ASSERT_TRUE(entry.complete());
    TEST_ASSERT_EQUAL_UINT32(47192, entry.value());
}

void test_encoder_counts_wrap() {
    PasskeyEntry entry;
    entry.setDigit(13);
    TEST_ASSERT_EQUAL(3, entry.digit(0));
    entry.setDigit(-1);
    TEST_ASSERT_EQUAL(9, entry.digit(0));
    entry.setDigit(-20);
    TEST_ASSERT_EQUAL(0, entry.digit(0));
}

void test_back_moves_and_cancels_on_the_first_digit() {
    PasskeyEntry entry;
    TEST_ASSERT_FALSE(entry.back());
    entry.setDigit(5);
    entry.next();
    entry.setDigit(6);
    TEST_ASSERT_TRUE(entry.back());
    TEST_ASSERT_EQUAL(0, entry.cursor());
    TEST_ASSERT_EQUAL(5, entry.digit(0));
    TEST_ASSERT_EQUAL(6, entry.digit(1));
}

void test_back_after_complete_returns_to_the_last_digit() {
    PasskeyEntry entry;
    for (int i = 0; i < PasskeyEntry::kDigits; ++i) entry.next();
    TEST_ASSERT_TRUE(entry.complete());
    TEST_ASSERT_TRUE(entry.back());
    TEST_ASSERT_EQUAL(PasskeyEntry::kDigits - 2, entry.cursor());
    TEST_ASSERT_FALSE(entry.complete());
}

void test_reset_clears_the_code() {
    PasskeyEntry entry;
    entry.setDigit(9);
    entry.next();
    entry.reset();
    TEST_ASSERT_EQUAL(0, entry.cursor());
    TEST_ASSERT_EQUAL_UINT32(0, entry.value());
}

void test_largest_code() {
    PasskeyEntry entry;
    for (int i = 0; i < PasskeyEntry::kDigits; ++i) {
        entry.setDigit(9);
        entry.next();
    }
    TEST_ASSERT_EQUAL_UINT32(999999, entry.value());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_starts_at_zero_on_the_first_digit);
    RUN_TEST(test_types_a_code);
    RUN_TEST(test_encoder_counts_wrap);
    RUN_TEST(test_back_moves_and_cancels_on_the_first_digit);
    RUN_TEST(test_back_after_complete_returns_to_the_last_digit);
    RUN_TEST(test_reset_clears_the_code);
    RUN_TEST(test_largest_code);
    return UNITY_END();
}
