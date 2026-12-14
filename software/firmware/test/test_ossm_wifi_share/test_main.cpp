#include <unity.h>

#include <string>

#include "devices/researchAndDesire/ossm/ossm_wifi_share.h"
#include "state/events.hpp"

using ossm_wifi_share::canSend;
using ossm_wifi_share::pairingWrite;

void test_builds_the_pairing_write() {
    TEST_ASSERT_EQUAL_STRING("9;Home;password1",
                             pairingWrite("Home", "password1").c_str());
}

void test_password_may_hold_separators() {
    // The OSSM keeps everything after the network name as the password.
    TEST_ASSERT_EQUAL_STRING("9;Home;pa;ss;word",
                             pairingWrite("Home", "pa;ss;word").c_str());
}

void test_open_network_has_no_password() {
    TEST_ASSERT_EQUAL_STRING("9;Cafe;", pairingWrite("Cafe", "").c_str());
}

void test_refuses_what_the_ossm_cannot_store() {
    TEST_ASSERT_FALSE(canSend("", "password1"));
    TEST_ASSERT_FALSE(canSend(std::string(33, 'a'), "password1"));
    TEST_ASSERT_TRUE(canSend(std::string(32, 'a'), "password1"));
    TEST_ASSERT_FALSE(canSend("Ho;me", "password1"));
    TEST_ASSERT_FALSE(canSend("Home", "short"));
    TEST_ASSERT_TRUE(canSend("Home", std::string(63, 'p')));
    TEST_ASSERT_FALSE(canSend("Home", std::string(64, 'p')));
    TEST_ASSERT_TRUE(pairingWrite("Ho;me", "password1").empty());
    TEST_ASSERT_TRUE(pairingWrite("Home", std::string(64, 'p')).empty());
}

void test_right_press_is_not_by_hand_unless_marked() {
    // services/rad_ble.cpp sends presses like this one; only main.cpp's
    // button handler marks a press as made on the remote itself, which
    // the Share Wi-Fi transitions require (state/guards.hpp pressedByHand).
    right_button_pressed requested{};
    TEST_ASSERT_FALSE(requested.byHand);
    right_button_pressed pressed;
    pressed.byHand = true;
    TEST_ASSERT_TRUE(pressed.byHand);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_builds_the_pairing_write);
    RUN_TEST(test_password_may_hold_separators);
    RUN_TEST(test_open_network_has_no_password);
    RUN_TEST(test_refuses_what_the_ossm_cannot_store);
    RUN_TEST(test_right_press_is_not_by_hand_unless_marked);
    return UNITY_END();
}
