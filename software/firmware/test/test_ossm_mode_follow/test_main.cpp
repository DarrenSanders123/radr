#include <unity.h>

#include <string>

#include "ossm_mode_follow_logic.h"

using namespace ossm_mode_follow;

namespace {

void test_ready_when_ossm_is_in_the_mode() {
    TEST_ASSERT_TRUE(next("strokeEngine.idle", "strokeEngine", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.pattern", "strokeEngine", 3) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.preflight", "strokeEngine", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("simplePenetration.idle", "simplePenetration", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("streaming.idle", "streaming", 0) == Step::Ready);
}

void test_warm_up_mode_is_reached_in_the_stroke_engine_states() {
    // go:warmUp lands in the Stroke Engine states.
    TEST_ASSERT_TRUE(next("strokeEngine", "warmUp", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.preflight", "warmUp", 0) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.idle", "warmUp", 1) == Step::Ready);
    TEST_ASSERT_TRUE(next("strokeEngine.pattern", "warmUp", 0) == Step::Ready);
    TEST_ASSERT_TRUE(inMode("strokeEngine.idle", "warmUp"));
    TEST_ASSERT_TRUE(inMode("strokeEngine.idle", "strokeEngine"));
    TEST_ASSERT_FALSE(inMode("menu.idle", "warmUp"));
    TEST_ASSERT_FALSE(inMode("simplePenetration.idle", "warmUp"));
    // The OSSM has no state called warmUp.
    TEST_ASSERT_FALSE(inMode("warmUp", "warmUp"));
    TEST_ASSERT_FALSE(inMode("strokeEngine.idle", ""));
}

void test_warm_up_mode_is_asked_for_again_after_homing() {
    // The follower sends go:<mode>, so the wanted mode stays "warmUp" and a
    // repeat after homing is go:warmUp, never go:strokeEngine.
    TEST_ASSERT_TRUE(next("idle", "warmUp", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("homing.forward", "warmUp", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("menu.idle", "warmUp", 0) == Step::Request);
    TEST_ASSERT_TRUE(next("menu.idle", "warmUp", kMaxRequests) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.idle", "warmUp", 0) == Step::GiveUp);
}

void test_waits_while_the_ossm_homes() {
    TEST_ASSERT_TRUE(next("homing", "strokeEngine", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("homing.forward", "strokeEngine", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("homing.backward", "simplePenetration", 0) == Step::WaitForHoming);
    TEST_ASSERT_TRUE(next("idle", "strokeEngine", 0) == Step::WaitForHoming);
    // Waiting does not use up requests.
    TEST_ASSERT_TRUE(next("homing.forward", "strokeEngine", kMaxRequests) == Step::WaitForHoming);
}

void test_requests_the_mode_from_the_menu_after_homing() {
    TEST_ASSERT_TRUE(next("menu.idle", "strokeEngine", 0) == Step::Request);
    TEST_ASSERT_TRUE(next("menu", "simplePenetration", 1) == Step::Request);
}

void test_gives_up_after_the_request_limit() {
    TEST_ASSERT_TRUE(next("menu.idle", "strokeEngine", kMaxRequests - 1) == Step::Request);
    TEST_ASSERT_TRUE(next("menu.idle", "strokeEngine", kMaxRequests) == Step::GiveUp);
}

void test_never_presses_through_an_error() {
    TEST_ASSERT_TRUE(next("error", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.idle", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("error.help", "strokeEngine", 0) == Step::GiveUp);
}

void test_stops_when_no_mode_is_wanted() {
    TEST_ASSERT_TRUE(next("homing.forward", "", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("menu.idle", "", 0) == Step::GiveUp);
}

void test_an_unreadable_state_is_requested_like_a_menu() {
    TEST_ASSERT_TRUE(next("", "strokeEngine", 0) == Step::Request);
    TEST_ASSERT_TRUE(next("unknown", "strokeEngine", 0) == Step::Request);
}

void test_parses_flat_state_read_result() {
    std::string state;
    TEST_ASSERT_TRUE(parseStateName(R"({"state":"homing.forward"})", state));
    TEST_ASSERT_EQUAL_STRING("homing.forward", state.c_str());
}

void test_parses_nested_state_read_result() {
    std::string state;
    TEST_ASSERT_TRUE(parseStateName(R"({"state":{"state":"menu.idle","v":1,"sequence":3}})", state));
    TEST_ASSERT_EQUAL_STRING("menu.idle", state.c_str());
}

void test_rejects_results_without_a_state() {
    std::string state;
    TEST_ASSERT_FALSE(parseStateName("", state));
    TEST_ASSERT_FALSE(parseStateName("not json", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"value":1})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":""})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":{"name":"menu"}})", state));
}

void test_rejects_state_names_that_are_not_state_names() {
    std::string state = "menu.idle";
    const std::string longest(64, 's');
    TEST_ASSERT_TRUE(parseStateName(R"({"state":")" + longest + R"("})", state));
    TEST_ASSERT_EQUAL(64, state.size());
    state = "menu.idle";
    TEST_ASSERT_FALSE(parseStateName(R"({"state":")" + std::string(65, 's') + R"("})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":")" + std::string(400, 's') + R"("})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":"menu idle"})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":"menu\nidle"})", state));
    TEST_ASSERT_FALSE(parseStateName(R"({"state":{"state":"menu%idle"}})", state));
    // A refused name leaves the last one.
    TEST_ASSERT_EQUAL_STRING("menu.idle", state.c_str());
}

void test_connect_never_presses_an_unknown_state() {
    // Test Rig 2026-11-23: an unreadable state let two presses restart an
    // OSSM on its error page.
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(false, "", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(false, "", "strokeEngine", false));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(false, "menu.idle", "strokeEngine", false));
}

void test_connect_never_presses_an_error_page() {
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "error.idle", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "error.help", "strokeEngine", false));
}

void test_connect_leaves_homing_to_the_follower() {
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "homing.forward", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "idle", "simplePenetration", true));
}

void test_connect_presses_once_from_the_menu_with_a_follower() {
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "simplePenetration", false));
}

void test_connect_presses_twice_only_on_old_firmware_in_the_menu() {
    TEST_ASSERT_EQUAL(ConnectAction::PressTwice,
                      connectAction(true, "menu.idle", "strokeEngine", false));
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "warmUp", true));
    TEST_ASSERT_EQUAL(ConnectAction::PressOnce,
                      connectAction(true, "menu.idle", "warmUp", false));
}

void test_connect_does_nothing_in_the_wanted_mode() {
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "strokeEngine.idle", "strokeEngine", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "strokeEngine.idle", "warmUp", true));
    TEST_ASSERT_EQUAL(ConnectAction::None,
                      connectAction(true, "menu.idle", "", true));
}

void test_playing_only_once_the_ossm_is_in_a_mode() {
    TEST_ASSERT_TRUE(isPlaying("strokeEngine.idle"));
    TEST_ASSERT_TRUE(isPlaying("strokeEngine.pattern"));
    TEST_ASSERT_TRUE(isPlaying("simplePenetration.idle"));
    TEST_ASSERT_TRUE(isPlaying("streaming.idle"));
    // The settings are reset when the preflight page is left.
    TEST_ASSERT_FALSE(isPlaying("strokeEngine.preflight"));
    TEST_ASSERT_FALSE(isPlaying("simplePenetration.preflight"));
    TEST_ASSERT_FALSE(isPlaying("streaming.preflight"));
    TEST_ASSERT_FALSE(isPlaying("menu.idle"));
    TEST_ASSERT_FALSE(isPlaying("homing.forward"));
    TEST_ASSERT_FALSE(isPlaying("idle"));
    TEST_ASSERT_FALSE(isPlaying("error.idle"));
    TEST_ASSERT_FALSE(isPlaying(""));
}

void test_connect_keeps_the_settings_of_a_playing_ossm() {
    TEST_ASSERT_EQUAL(ConnectSettings::Keep,
                      connectSettings(true, "strokeEngine.idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Keep,
                      connectSettings(true, "simplePenetration.idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Keep,
                      connectSettings(true, "streaming.idle"));
}

void test_connect_takes_the_entry_settings_of_an_ossm_yet_to_enter() {
    // From the menu the request resets the OSSM's settings; after homing or
    // preflight the OSSM resets them when it gets there.
    TEST_ASSERT_EQUAL(ConnectSettings::Entry, connectSettings(true, "menu.idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Entry,
                      connectSettings(true, "homing.forward"));
    TEST_ASSERT_EQUAL(ConnectSettings::Entry, connectSettings(true, "idle"));
    TEST_ASSERT_EQUAL(ConnectSettings::Entry,
                      connectSettings(true, "strokeEngine.preflight"));
}

void test_connect_never_hides_the_speed_of_an_unknown_state() {
    TEST_ASSERT_EQUAL(ConnectSettings::EntryExceptSpeed,
                      connectSettings(false, ""));
    TEST_ASSERT_EQUAL(ConnectSettings::EntryExceptSpeed,
                      connectSettings(false, "strokeEngine.idle"));
}

}  // namespace

void test_never_presses_into_an_update_or_a_restart() {
    // On "update available" a press starts the install.
    TEST_ASSERT_TRUE(neverPress("update.available"));
    TEST_ASSERT_TRUE(neverPress("update.checking"));
    TEST_ASSERT_TRUE(neverPress("update.installing"));
    TEST_ASSERT_TRUE(neverPress("restart"));
    TEST_ASSERT_TRUE(neverPress("error.idle"));
    TEST_ASSERT_TRUE(neverPress("error.help"));
    TEST_ASSERT_FALSE(neverPress("menu.idle"));
    TEST_ASSERT_FALSE(neverPress("homing.forward"));
    TEST_ASSERT_FALSE(neverPress("strokeEngine.idle"));
    TEST_ASSERT_FALSE(neverPress(""));
    TEST_ASSERT_TRUE(next("update.available", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(next("restart", "strokeEngine", 0) == Step::GiveUp);
    TEST_ASSERT_TRUE(connectAction(true, "update.available", "strokeEngine", true) ==
                     ConnectAction::None);
    TEST_ASSERT_TRUE(connectAction(true, "update.available", "strokeEngine", false) ==
                     ConnectAction::None);
    TEST_ASSERT_TRUE(connectAction(true, "restart", "simplePenetration", true) ==
                     ConnectAction::None);
}

void test_homing_covers_the_boot_state() {
    TEST_ASSERT_TRUE(isHoming("idle"));
    TEST_ASSERT_TRUE(isHoming("homing"));
    TEST_ASSERT_TRUE(isHoming("homing.forward"));
    TEST_ASSERT_TRUE(isHoming("homing.backward"));
    TEST_ASSERT_FALSE(isHoming("menu.idle"));
    TEST_ASSERT_FALSE(isHoming("strokeEngine.idle"));
    TEST_ASSERT_FALSE(isHoming("error.idle"));
    TEST_ASSERT_FALSE(isHoming(""));
}

void test_pick_presses_from_the_menu() {
    TEST_ASSERT_TRUE(pickAction(true, "menu.idle", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(true, "menu", "simplePenetration") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(true, "menu.idle", "warmUp") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(true, "menu.idle", "streaming") == PickAction::Press);
    // An info page is left with a press, as the follower does.
    TEST_ASSERT_TRUE(pickAction(true, "help", "strokeEngine") == PickAction::Press);
}

void test_pick_never_presses_an_error_page() {
    // Two picks on the error page restarted the OSSM on both test rigs.
    for (const char *mode : {"strokeEngine", "simplePenetration", "streaming", "warmUp"}) {
        TEST_ASSERT_TRUE(pickAction(true, "error", mode) == PickAction::Leave);
        TEST_ASSERT_TRUE(pickAction(true, "error.idle", mode) == PickAction::Leave);
        TEST_ASSERT_TRUE(pickAction(true, "error.help", mode) == PickAction::Leave);
    }
}

void test_pick_never_presses_an_update_or_a_restart() {
    TEST_ASSERT_TRUE(pickAction(true, "update.available", "strokeEngine") == PickAction::Leave);
    TEST_ASSERT_TRUE(pickAction(true, "update.installing", "strokeEngine") == PickAction::Leave);
    TEST_ASSERT_TRUE(pickAction(true, "restart", "strokeEngine") == PickAction::Leave);
}

void test_pick_leaves_homing_to_the_follower() {
    TEST_ASSERT_TRUE(pickAction(true, "idle", "strokeEngine") == PickAction::WaitForHoming);
    TEST_ASSERT_TRUE(pickAction(true, "homing.forward", "strokeEngine") ==
                     PickAction::WaitForHoming);
    TEST_ASSERT_TRUE(pickAction(true, "homing.backward", "warmUp") ==
                     PickAction::WaitForHoming);
    // The follower then asks from the menu.
    TEST_ASSERT_TRUE(next("menu.idle", "warmUp", 0) == Step::Request);
}

void test_pick_sends_nothing_to_an_ossm_already_in_the_mode() {
    TEST_ASSERT_TRUE(pickAction(true, "strokeEngine.idle", "strokeEngine") ==
                     PickAction::AlreadyThere);
    TEST_ASSERT_TRUE(pickAction(true, "strokeEngine.pattern", "warmUp") ==
                     PickAction::AlreadyThere);
    TEST_ASSERT_TRUE(pickAction(true, "simplePenetration.idle", "simplePenetration") ==
                     PickAction::AlreadyThere);
    // Another mode is still asked for.
    TEST_ASSERT_TRUE(pickAction(true, "strokeEngine.idle", "simplePenetration") ==
                     PickAction::Press);
}

void test_pick_presses_when_the_state_could_not_be_read() {
    // As before the state was read: old OSSM firmware, or no answer in time.
    TEST_ASSERT_TRUE(pickAction(false, "", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(false, "error.idle", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(pickAction(false, "homing.forward", "simplePenetration") ==
                     PickAction::Press);
}

void test_menu_command_is_skipped_only_while_the_ossm_is_known_to_home() {
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing.forward", 0));
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing.backward", 700));
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing", kMenuStateFreshMs));
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "idle", 100));
}

void test_menu_command_is_sent_when_the_state_is_old_or_unknown() {
    // The OSSM may have gone on to a play mode since.
    TEST_ASSERT_TRUE(menuCommandNeeded(true, "homing.forward", kMenuStateFreshMs + 1));
    TEST_ASSERT_TRUE(menuCommandNeeded(true, "idle", 60000));
    TEST_ASSERT_TRUE(menuCommandNeeded(false, "", 0));
    TEST_ASSERT_TRUE(menuCommandNeeded(false, "homing.forward", 0));
}

void test_menu_command_is_sent_in_every_other_state() {
    for (const char *state :
         {"menu.idle", "strokeEngine.idle", "strokeEngine.pattern", "strokeEngine.preflight",
          "simplePenetration.idle", "streaming.idle", "error.idle", "error.help", "help",
          "wifi", "pairing", "update.available", "update.idle", "restart", "", "unknown"}) {
        TEST_ASSERT_TRUE_MESSAGE(menuCommandNeeded(true, state, 0), state);
    }
}

void test_update_result_pages_are_pressed_back_to_the_menu() {
    // "No update" and "update failed" leave for the menu on a press.
    TEST_ASSERT_FALSE(neverPress("update.idle"));
    TEST_ASSERT_FALSE(neverPress("update.failed"));
    TEST_ASSERT_TRUE(next("update.idle", "strokeEngine", 0) == Step::Request);
    TEST_ASSERT_TRUE(pickAction(true, "update.failed", "strokeEngine") == PickAction::Press);
    TEST_ASSERT_TRUE(connectAction(true, "update.idle", "strokeEngine", true) ==
                     ConnectAction::PressOnce);
    // The bare "update" state is on its way to a check: still never pressed.
    TEST_ASSERT_TRUE(neverPress("update"));
}

// Picking the mode the OSSM already plays reads its settings; on that
// mode's preflight page the OSSM is about to reset them.
void test_a_pick_reads_settings_only_from_a_playing_ossm() {
    using ossm_mode_follow::PickAction;
    using ossm_mode_follow::pickReadsSettings;
    TEST_ASSERT_TRUE(pickReadsSettings(PickAction::AlreadyThere, "strokeEngine.idle"));
    TEST_ASSERT_TRUE(pickReadsSettings(PickAction::AlreadyThere, "strokeEngine.pattern"));
    TEST_ASSERT_TRUE(pickReadsSettings(PickAction::AlreadyThere, "simplePenetration.idle"));
    TEST_ASSERT_FALSE(pickReadsSettings(PickAction::AlreadyThere, "strokeEngine.preflight"));
    TEST_ASSERT_FALSE(pickReadsSettings(PickAction::AlreadyThere, "streaming.preflight"));
    TEST_ASSERT_FALSE(pickReadsSettings(PickAction::Press, "menu.idle"));
}

void test_an_old_homing_read_is_refreshed_before_go_menu() {
    TEST_ASSERT_TRUE(menuStateReadNeeded(true, "homing.forward", kMenuStateFreshMs + 1));
    TEST_ASSERT_TRUE(menuStateReadNeeded(true, "idle", 60000));
    // A fresh one is used as it is, and nothing else is worth a read.
    TEST_ASSERT_FALSE(menuStateReadNeeded(true, "homing.forward", kMenuStateFreshMs));
    TEST_ASSERT_FALSE(menuStateReadNeeded(true, "menu.idle", 60000));
    TEST_ASSERT_FALSE(menuStateReadNeeded(true, "strokeEngine.idle", 60000));
    TEST_ASSERT_FALSE(menuStateReadNeeded(false, "homing.forward", 60000));
    // The refreshed read (age 0) then decides: still homing, no go:menu.
    TEST_ASSERT_FALSE(menuCommandNeeded(true, "homing.backward", 0));
    TEST_ASSERT_TRUE(menuCommandNeeded(true, "menu.idle", 0));
    // A refresh that got no answer leaves the state unknown: go:menu is sent.
    TEST_ASSERT_TRUE(menuCommandNeeded(false, "homing.forward", 0));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_ready_when_ossm_is_in_the_mode);
    RUN_TEST(test_warm_up_mode_is_reached_in_the_stroke_engine_states);
    RUN_TEST(test_warm_up_mode_is_asked_for_again_after_homing);
    RUN_TEST(test_waits_while_the_ossm_homes);
    RUN_TEST(test_requests_the_mode_from_the_menu_after_homing);
    RUN_TEST(test_gives_up_after_the_request_limit);
    RUN_TEST(test_never_presses_through_an_error);
    RUN_TEST(test_stops_when_no_mode_is_wanted);
    RUN_TEST(test_an_unreadable_state_is_requested_like_a_menu);
    RUN_TEST(test_parses_flat_state_read_result);
    RUN_TEST(test_parses_nested_state_read_result);
    RUN_TEST(test_rejects_results_without_a_state);
    RUN_TEST(test_rejects_state_names_that_are_not_state_names);
    RUN_TEST(test_connect_never_presses_an_unknown_state);
    RUN_TEST(test_connect_never_presses_an_error_page);
    RUN_TEST(test_connect_leaves_homing_to_the_follower);
    RUN_TEST(test_connect_presses_once_from_the_menu_with_a_follower);
    RUN_TEST(test_connect_presses_twice_only_on_old_firmware_in_the_menu);
    RUN_TEST(test_connect_does_nothing_in_the_wanted_mode);
    RUN_TEST(test_playing_only_once_the_ossm_is_in_a_mode);
    RUN_TEST(test_connect_keeps_the_settings_of_a_playing_ossm);
    RUN_TEST(test_connect_takes_the_entry_settings_of_an_ossm_yet_to_enter);
    RUN_TEST(test_connect_never_hides_the_speed_of_an_unknown_state);
    RUN_TEST(test_never_presses_into_an_update_or_a_restart);
    RUN_TEST(test_homing_covers_the_boot_state);
    RUN_TEST(test_pick_presses_from_the_menu);
    RUN_TEST(test_pick_never_presses_an_error_page);
    RUN_TEST(test_pick_never_presses_an_update_or_a_restart);
    RUN_TEST(test_pick_leaves_homing_to_the_follower);
    RUN_TEST(test_pick_sends_nothing_to_an_ossm_already_in_the_mode);
    RUN_TEST(test_pick_presses_when_the_state_could_not_be_read);
    RUN_TEST(test_menu_command_is_skipped_only_while_the_ossm_is_known_to_home);
    RUN_TEST(test_menu_command_is_sent_when_the_state_is_old_or_unknown);
    RUN_TEST(test_menu_command_is_sent_in_every_other_state);
    RUN_TEST(test_update_result_pages_are_pressed_back_to_the_menu);
    RUN_TEST(test_an_old_homing_read_is_refreshed_before_go_menu);
    RUN_TEST(test_a_pick_reads_settings_only_from_a_playing_ossm);
    return UNITY_END();
}
