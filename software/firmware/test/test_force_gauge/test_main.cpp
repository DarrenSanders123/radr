#include <unity.h>

#include <cstring>

#include "force_gauge_logic.h"

using force_gauge::bar;
using force_gauge::readInt;

namespace {

bool read(const char *json, const char *key, int &out) {
    return readInt(json, std::strlen(json), key, out);
}

// The OSSM's status notification as its firmware writes it.
void test_reads_the_force_reading_from_the_status_notification() {
    const char *json =
        "{\"state\":\"strokeEngine\",\"powered\":true,\"batteryPercent\":null,"
        "\"charging\":null,\"positionMm\":41.25,\"sessionDistanceMeters\":3.2,"
        "\"sessionStrokeCount\":18,\"forceLoad\":27,\"forceLimit\":30}";
    int value = -1;
    TEST_ASSERT_TRUE(read(json, "forceLoad", value));
    TEST_ASSERT_EQUAL_INT(27, value);
    TEST_ASSERT_TRUE(read(json, "forceLimit", value));
    TEST_ASSERT_EQUAL_INT(30, value);
}

// An OSSM without an OSSM HAT, or older firmware, sends no reading.
void test_no_reading_without_the_key() {
    int value = 55;
    TEST_ASSERT_FALSE(read("{\"state\":\"menu.idle\",\"positionMm\":0}", "forceLoad", value));
    TEST_ASSERT_FALSE(read("{\"forceLoadPeak\":9}", "forceLoad", value));
    TEST_ASSERT_FALSE(read("", "forceLoad", value));
    TEST_ASSERT_FALSE(readInt(nullptr, 0, "forceLoad", value));
    TEST_ASSERT_EQUAL_INT(55, value);
}

void test_a_value_that_is_not_a_number_is_no_reading() {
    int value = 55;
    TEST_ASSERT_FALSE(read("{\"forceLoad\":null}", "forceLoad", value));
    TEST_ASSERT_FALSE(read("{\"forceLoad\":\"27\"}", "forceLoad", value));
    TEST_ASSERT_EQUAL_INT(55, value);
}

// A notification longer than the link allows arrives cut short.
void test_a_reading_cut_off_by_the_end_is_not_used() {
    const char *json = "{\"state\":\"strokeEngine\",\"forceLoad\":27,\"forceLimit\":30}";
    int value = 55;
    for (size_t length = 0; length < std::strlen(json); length++) {
        const bool found = readInt(json, length, "forceLoad", value);
        // Only once the comma after 27 has arrived.
        TEST_ASSERT_EQUAL(length >= std::strlen("{\"state\":\"strokeEngine\",\"forceLoad\":27,"),
                          found);
        if (found) TEST_ASSERT_EQUAL_INT(27, value);
    }
}

void test_spaces_and_signs() {
    int value = 0;
    TEST_ASSERT_TRUE(read("{\"forceLoad\" : 8 }", "forceLoad", value));
    TEST_ASSERT_EQUAL_INT(8, value);
    TEST_ASSERT_TRUE(read("{\"forceLoad\":-3}", "forceLoad", value));
    TEST_ASSERT_EQUAL_INT(-3, value);
    TEST_ASSERT_TRUE(read("{\"forceLoad\":99999999999999}", "forceLoad", value));
    TEST_ASSERT_GREATER_THAN_INT(100, value);  // clamped by the caller
}

// One pixel per percent: the fill reaches the tick as the reading reaches
// the limit.
void test_the_fill_meets_the_tick_at_the_limit() {
    TEST_ASSERT_EQUAL_INT(0, bar(0, 30, 100).fill);
    TEST_ASSERT_EQUAL_INT(30, bar(0, 30, 100).tick);
    TEST_ASSERT_EQUAL_INT(18, bar(18, 30, 100).fill);
    TEST_ASSERT_EQUAL_INT(30, bar(30, 30, 100).fill);
    TEST_ASSERT_EQUAL_INT(100, bar(100, 30, 100).fill);
}

void test_no_tick_when_the_limit_is_off() {
    TEST_ASSERT_EQUAL_INT(-1, bar(40, 100, 100).tick);
    TEST_ASSERT_EQUAL_INT(40, bar(40, 100, 100).fill);
}

void test_out_of_range_values_stay_inside_the_bar() {
    TEST_ASSERT_EQUAL_INT(0, bar(-5, 30, 80).fill);
    TEST_ASSERT_EQUAL_INT(80, bar(250, 30, 80).fill);
    TEST_ASSERT_EQUAL_INT(0, bar(10, -4, 80).tick);
    TEST_ASSERT_EQUAL_INT(78, bar(10, 99, 80).tick);
    TEST_ASSERT_EQUAL_INT(0, bar(50, 30, 0).fill);
    TEST_ASSERT_EQUAL_INT(-1, bar(50, 30, 0).tick);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_the_force_reading_from_the_status_notification);
    RUN_TEST(test_no_reading_without_the_key);
    RUN_TEST(test_a_value_that_is_not_a_number_is_no_reading);
    RUN_TEST(test_a_reading_cut_off_by_the_end_is_not_used);
    RUN_TEST(test_spaces_and_signs);
    RUN_TEST(test_the_fill_meets_the_tick_at_the_limit);
    RUN_TEST(test_no_tick_when_the_limit_is_off);
    RUN_TEST(test_out_of_range_values_stay_inside_the_bar);
    return UNITY_END();
}
