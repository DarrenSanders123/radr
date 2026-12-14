#include <unity.h>

#include <cstring>

#include "devices/researchAndDesire/ossm/ossm_link_security.h"

using ossm_link::Security;

static Security parse(const char *json) {
    return ossm_link::parseSecurity(json, std::strlen(json));
}

void test_paired_protocol_info() {
    TEST_ASSERT_EQUAL(Security::Paired,
                      parse(R"({"protocol":"rad-ble","version":1,"security":"paired"})"));
}

void test_open_protocol_info() {
    TEST_ASSERT_EQUAL(Security::Open,
                      parse(R"({"protocol":"rad-ble","version":1,"security":"open"})"));
}

void test_library_before_pairing_is_open() {
    TEST_ASSERT_EQUAL(Security::Open,
                      parse(R"({"protocol":"rad-ble","version":1,"deviceType":"OSSM"})"));
}

void test_unreadable_or_foreign_is_unknown() {
    TEST_ASSERT_EQUAL(Security::Unknown, parse(""));
    TEST_ASSERT_EQUAL(Security::Unknown, parse("not json"));
    TEST_ASSERT_EQUAL(Security::Unknown, parse(R"({"security":"paired"})"));
    TEST_ASSERT_EQUAL(Security::Unknown,
                      parse(R"({"protocol":"rad-ble","security":"bonded"})"));
    TEST_ASSERT_EQUAL(Security::Unknown, ossm_link::parseSecurity(nullptr, 0));
}

void test_open_or_unknown_ossm_connects_without_pairing() {
    using ossm_link::Step;
    TEST_ASSERT_EQUAL(Step::Connect, ossm_link::nextStep(Security::Open, false, false));
    TEST_ASSERT_EQUAL(Step::Connect, ossm_link::nextStep(Security::Open, true, true));
    TEST_ASSERT_EQUAL(Step::Connect, ossm_link::nextStep(Security::Unknown, false, true));
}

void test_paired_ossm_asks_before_first_pairing() {
    using ossm_link::Step;
    TEST_ASSERT_EQUAL(Step::AskToPair, ossm_link::nextStep(Security::Paired, false, false));
    // Pair pressed, or a stored bond: secure the link now.
    TEST_ASSERT_EQUAL(Step::Secure, ossm_link::nextStep(Security::Paired, true, false));
    TEST_ASSERT_EQUAL(Step::Secure, ossm_link::nextStep(Security::Paired, false, true));
    TEST_ASSERT_EQUAL(Step::Secure, ossm_link::nextStep(Security::Paired, true, true));
}

void test_wifi_password_only_over_code_paired_link() {
    TEST_ASSERT_TRUE(ossm_link::maySendWifiPassword(Security::Paired, true, true, 16));
    // An open OSSM never gets it, whatever the link.
    TEST_ASSERT_FALSE(ossm_link::maySendWifiPassword(Security::Open, true, true, 16));
    TEST_ASSERT_FALSE(ossm_link::maySendWifiPassword(Security::Unknown, true, true, 16));
    // Encrypted without a code (Just Works), not encrypted, or a short key.
    TEST_ASSERT_FALSE(ossm_link::maySendWifiPassword(Security::Paired, true, false, 16));
    TEST_ASSERT_FALSE(ossm_link::maySendWifiPassword(Security::Paired, false, false, 0));
    TEST_ASSERT_FALSE(ossm_link::maySendWifiPassword(Security::Paired, true, true, 7));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_paired_protocol_info);
    RUN_TEST(test_open_protocol_info);
    RUN_TEST(test_library_before_pairing_is_open);
    RUN_TEST(test_unreadable_or_foreign_is_unknown);
    RUN_TEST(test_open_or_unknown_ossm_connects_without_pairing);
    RUN_TEST(test_paired_ossm_asks_before_first_pairing);
    RUN_TEST(test_wifi_password_only_over_code_paired_link);
    return UNITY_END();
}
