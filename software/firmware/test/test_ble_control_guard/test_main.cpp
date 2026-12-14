#include <unity.h>

#include "ble_control_consent.h"
#include "ble_pairing_view.h"
#include "remote_raise_limit.h"

using ble_consent::Check;
using ble_consent::Gate;
using ble_consent::kArmMs;
using ble_consent::kPromptMs;
using ble_consent::kQuietMs;

namespace {

constexpr uint32_t kLease = 0x1234u;
constexpr uint32_t kOther = 0x9876u;

void assertCheck(Check expected, Check actual) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual));
}

// --- which operations need approval ---

void test_reads_need_no_approval() {
    TEST_ASSERT_TRUE(ble_consent::isReadOnlyOperation("sensor.read"));
    TEST_ASSERT_TRUE(ble_consent::isReadOnlyOperation("setting.read"));
    TEST_ASSERT_TRUE(ble_consent::isReadOnlyOperation("sensor.readMany"));
    TEST_ASSERT_TRUE(ble_consent::isReadOnlyOperation("output.read"));
    TEST_ASSERT_TRUE(ble_consent::isReadOnlyOperation("wifi.status"));
    TEST_ASSERT_TRUE(ble_consent::isReadOnlyOperation("ota.capabilities"));
}

void test_everything_else_needs_approval() {
    const char *const operations[] = {
        "target.set",  "input.emit",    "event.emit",   "encoder.set",
        "encoder.delta", "setting.write", "setting.reset", "indicator.set",
        "haptic.set",  "audio.set",     "display.set",  "ota.start",
        "readMany",    "read",          "",             "x.reader",
    };
    for (const char *operation : operations)
        TEST_ASSERT_FALSE_MESSAGE(ble_consent::isReadOnlyOperation(operation),
                                  operation);
    TEST_ASSERT_FALSE(ble_consent::isReadOnlyOperation(nullptr));
}

// --- the gate ---

void test_a_new_lease_is_not_allowed_and_may_ask() {
    Gate gate;
    assertCheck(Check::Ask, gate.check(kLease, 5000));
    TEST_ASSERT_FALSE(gate.approved());
}

void test_a_request_without_a_lease_never_asks() {
    Gate gate;
    assertCheck(Check::NoLease, gate.check(0, 5000));
    TEST_ASSERT_FALSE(gate.open(0, 5000));
}

void test_allow_approves_the_lease_on_screen() {
    Gate gate;
    TEST_ASSERT_TRUE(gate.open(kLease, 1000));
    assertCheck(Check::Waiting, gate.check(kLease, 1500));
    TEST_ASSERT_TRUE(gate.approve(1000 + kArmMs));
    assertCheck(Check::Allowed, gate.check(kLease, 3000));
    TEST_ASSERT_TRUE(gate.approved());
    TEST_ASSERT_FALSE(gate.prompting());
}

void test_approval_belongs_to_one_lease() {
    Gate gate;
    gate.open(kLease, 1000);
    gate.approve(1000 + kArmMs);
    assertCheck(Check::Ask, gate.check(kOther, 3000));
}

void test_a_press_in_the_first_second_does_not_approve() {
    Gate gate;
    gate.open(kLease, 1000);
    TEST_ASSERT_FALSE(gate.armed(1000));
    TEST_ASSERT_FALSE(gate.approve(1000 + kArmMs - 1));
    TEST_ASSERT_TRUE(gate.prompting());
    assertCheck(Check::Waiting, gate.check(kLease, 1000 + kArmMs - 1));
}

void test_a_timed_out_prompt_cannot_be_approved() {
    Gate gate;
    gate.open(kLease, 1000);
    TEST_ASSERT_FALSE(gate.approve(1000 + kPromptMs));
    TEST_ASSERT_FALSE(gate.approved());
}

void test_a_stale_prompt_counts_as_refused() {
    Gate gate;
    gate.open(kLease, 1000);
    assertCheck(Check::Quiet, gate.check(kLease, 1000 + kPromptMs));
    TEST_ASSERT_FALSE(gate.prompting());
}

void test_another_lease_waits_while_a_prompt_is_open() {
    Gate gate;
    gate.open(kLease, 1000);
    assertCheck(Check::Quiet, gate.check(kOther, 2000));
    TEST_ASSERT_FALSE(gate.open(kOther, 2000));
}

void test_deny_keeps_every_app_quiet_for_a_while() {
    Gate gate;
    gate.open(kLease, 1000);
    gate.close(4000);
    TEST_ASSERT_FALSE(gate.approved());
    assertCheck(Check::Quiet, gate.check(kLease, 4000 + kQuietMs - 1));
    assertCheck(Check::Quiet, gate.check(kOther, 4000 + kQuietMs - 1));
    TEST_ASSERT_FALSE(gate.open(kOther, 4000 + kQuietMs - 1));
    assertCheck(Check::Ask, gate.check(kOther, 4000 + kQuietMs));
}

void test_closing_without_a_prompt_changes_nothing() {
    Gate gate;
    gate.close(1000);
    assertCheck(Check::Ask, gate.check(kLease, 1001));
}

void test_a_withdrawn_prompt_may_ask_again_at_once() {
    Gate gate;
    gate.open(kLease, 1000);
    gate.withdraw(kLease);
    TEST_ASSERT_FALSE(gate.prompting());
    assertCheck(Check::Ask, gate.check(kLease, 1001));
}

void test_withdraw_leaves_another_leases_prompt() {
    Gate gate;
    gate.open(kLease, 1000);
    gate.withdraw(kOther);
    TEST_ASSERT_TRUE(gate.prompting());
}

void test_approval_ends_with_its_lease() {
    Gate gate;
    gate.open(kLease, 1000);
    gate.approve(1000 + kArmMs);
    gate.leaseEnded(5000);
    TEST_ASSERT_FALSE(gate.approved());
    // An approved lease ending is not a refusal: the next app may ask.
    assertCheck(Check::Ask, gate.check(kLease, 5001));
}

void test_a_lease_ending_during_its_prompt_counts_as_refused() {
    Gate gate;
    gate.open(kLease, 1000);
    gate.leaseEnded(2000);
    TEST_ASSERT_FALSE(gate.prompting());
    TEST_ASSERT_FALSE(gate.approve(2000 + kArmMs));
    assertCheck(Check::Quiet, gate.check(kOther, 2001));
}

void test_millis_wraparound() {
    Gate gate;
    const uint32_t start = UINT32_MAX - 200;
    gate.open(kLease, start);
    TEST_ASSERT_TRUE(gate.approve(start + kArmMs));  // wraps past zero
    assertCheck(Check::Allowed, gate.check(kLease, start + 5000));
}

// --- raising controls ---

void test_lowering_is_never_held_back() {
    raise_limit::Limiter limiter;
    const auto step = limiter.apply(100, 0, 0);
    TEST_ASSERT_EQUAL_INT(0, step.value);
    TEST_ASSERT_FALSE(step.limited);
    const auto again = limiter.apply(50, 10, 1);
    TEST_ASSERT_EQUAL_INT(10, again.value);
}

void test_one_request_cannot_go_from_zero_to_full() {
    raise_limit::Limiter limiter;
    const auto step = limiter.apply(0, 100, 1000);
    TEST_ASSERT_EQUAL_INT(raise_limit::kMaxRaise, step.value);
    TEST_ASSERT_TRUE(step.limited);
}

void test_a_small_raise_goes_through() {
    raise_limit::Limiter limiter;
    const auto step = limiter.apply(30, 35, 1000);
    TEST_ASSERT_EQUAL_INT(35, step.value);
    TEST_ASSERT_FALSE(step.limited);
}

void test_raises_are_spaced_out() {
    raise_limit::Limiter limiter;
    limiter.apply(0, 10, 1000);
    const auto early =
        limiter.apply(10, 20, 1000 + raise_limit::kRaiseIntervalMs - 1);
    TEST_ASSERT_EQUAL_INT(10, early.value);
    TEST_ASSERT_TRUE(early.limited);
    const auto onTime =
        limiter.apply(10, 20, 1000 + raise_limit::kRaiseIntervalMs);
    TEST_ASSERT_EQUAL_INT(20, onTime.value);
    TEST_ASSERT_FALSE(onTime.limited);
}

void test_lowering_between_raises_is_immediate() {
    raise_limit::Limiter limiter;
    limiter.apply(0, 10, 1000);
    const auto step = limiter.apply(10, 0, 1001);
    TEST_ASSERT_EQUAL_INT(0, step.value);
    TEST_ASSERT_FALSE(step.limited);
}

void test_full_speed_takes_many_requests() {
    raise_limit::Limiter limiter;
    int value = 0;
    uint32_t now = 0;
    int requests = 0;
    while (value < 100) {
        value = limiter.apply(value, 100, now).value;
        now += raise_limit::kRaiseIntervalMs;
        ++requests;
    }
    TEST_ASSERT_EQUAL_INT(10, requests);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(9 * raise_limit::kRaiseIntervalMs,
                                        now - raise_limit::kRaiseIntervalMs);
}

}  // namespace

// --- Bluetooth Pairing page ---

using ble_pairing::Status;
using ble_pairing::Tracker;

void assertStatus(Status expected, const Tracker &tracker) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected),
                          static_cast<int>(tracker.view().status));
}

void test_pairing_page_starts_closed() {
    Tracker tracker;
    assertStatus(Status::Closed, tracker);
    TEST_ASSERT_EQUAL_UINT32(0, tracker.view().passkey);
}

void test_pairing_shows_the_code_then_paired() {
    Tracker tracker;
    tracker.windowOpened();
    assertStatus(Status::Waiting, tracker);
    tracker.passkeyShown(42);
    assertStatus(Status::ShowingCode, tracker);
    TEST_ASSERT_EQUAL_UINT32(42, tracker.view().passkey);
    tracker.finished(true);
    tracker.windowClosed();
    assertStatus(Status::Paired, tracker);
    TEST_ASSERT_EQUAL_UINT32(0, tracker.view().passkey);
}

void test_paired_survives_the_window_closing_first() {
    Tracker tracker;
    tracker.windowOpened();
    tracker.passkeyShown(123456);
    tracker.windowClosed();
    tracker.finished(true);
    assertStatus(Status::Paired, tracker);
}

void test_failed_pairing_keeps_the_window_and_tries_again() {
    Tracker tracker;
    tracker.windowOpened();
    tracker.passkeyShown(111111);
    tracker.finished(false);
    assertStatus(Status::Failed, tracker);
    TEST_ASSERT_EQUAL_UINT32(0, tracker.view().passkey);
    tracker.passkeyShown(222222);
    assertStatus(Status::ShowingCode, tracker);
    TEST_ASSERT_EQUAL_UINT32(222222, tracker.view().passkey);
}

void test_window_timing_out_closes_the_page() {
    Tracker tracker;
    tracker.windowOpened();
    tracker.windowClosed();
    assertStatus(Status::Closed, tracker);
    tracker.windowOpened();
    tracker.passkeyShown(5);
    tracker.finished(false);
    tracker.windowClosed();
    assertStatus(Status::Closed, tracker);
}

void test_window_closing_mid_pairing_hides_the_code() {
    Tracker tracker;
    tracker.windowOpened();
    tracker.passkeyShown(654321);
    tracker.windowClosed();
    assertStatus(Status::Closed, tracker);
    TEST_ASSERT_EQUAL_UINT32(0, tracker.view().passkey);
}

void test_reopening_after_paired_waits_again() {
    Tracker tracker;
    tracker.windowOpened();
    tracker.passkeyShown(1);
    tracker.finished(true);
    tracker.windowOpened();
    assertStatus(Status::Waiting, tracker);
}

void test_passkey_is_six_digits_with_a_space() {
    char text[8];
    ble_pairing::formatPasskey(123456, text);
    TEST_ASSERT_EQUAL_STRING("123 456", text);
    ble_pairing::formatPasskey(42, text);
    TEST_ASSERT_EQUAL_STRING("000 042", text);
    ble_pairing::formatPasskey(0, text);
    TEST_ASSERT_EQUAL_STRING("000 000", text);
    ble_pairing::formatPasskey(1999999, text);
    TEST_ASSERT_EQUAL_STRING("999 999", text);
}


int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_reads_need_no_approval);
    RUN_TEST(test_everything_else_needs_approval);
    RUN_TEST(test_a_new_lease_is_not_allowed_and_may_ask);
    RUN_TEST(test_a_request_without_a_lease_never_asks);
    RUN_TEST(test_allow_approves_the_lease_on_screen);
    RUN_TEST(test_approval_belongs_to_one_lease);
    RUN_TEST(test_a_press_in_the_first_second_does_not_approve);
    RUN_TEST(test_a_timed_out_prompt_cannot_be_approved);
    RUN_TEST(test_a_stale_prompt_counts_as_refused);
    RUN_TEST(test_another_lease_waits_while_a_prompt_is_open);
    RUN_TEST(test_deny_keeps_every_app_quiet_for_a_while);
    RUN_TEST(test_closing_without_a_prompt_changes_nothing);
    RUN_TEST(test_a_withdrawn_prompt_may_ask_again_at_once);
    RUN_TEST(test_withdraw_leaves_another_leases_prompt);
    RUN_TEST(test_approval_ends_with_its_lease);
    RUN_TEST(test_a_lease_ending_during_its_prompt_counts_as_refused);
    RUN_TEST(test_millis_wraparound);
    RUN_TEST(test_lowering_is_never_held_back);
    RUN_TEST(test_one_request_cannot_go_from_zero_to_full);
    RUN_TEST(test_a_small_raise_goes_through);
    RUN_TEST(test_raises_are_spaced_out);
    RUN_TEST(test_lowering_between_raises_is_immediate);
    RUN_TEST(test_full_speed_takes_many_requests);
    RUN_TEST(test_pairing_page_starts_closed);
    RUN_TEST(test_pairing_shows_the_code_then_paired);
    RUN_TEST(test_paired_survives_the_window_closing_first);
    RUN_TEST(test_failed_pairing_keeps_the_window_and_tries_again);
    RUN_TEST(test_window_timing_out_closes_the_page);
    RUN_TEST(test_window_closing_mid_pairing_hides_the_code);
    RUN_TEST(test_reopening_after_paired_waits_again);
    RUN_TEST(test_passkey_is_six_digits_with_a_space);
    return UNITY_END();
}
