#include <unity.h>

#include <climits>
#include <cstring>
#include <string>

#include "ossm_command_logic.h"

using ossm_command::Setting;

namespace {

// The OSSM's acceptance rules for the legacy command characteristic, copied
// from OSSM software/firmware/src/command/command_pattern.hpp
// (isValidBleCommand) plus its value range check (commands.hpp
// setCommandValue: 0..100 written without leading zeros). Keep in step.
// go:warmUp and set:force are the force limit additions (OSSM HAT).
bool startsWith(const std::string &text, const char *prefix) {
    return text.rfind(prefix, 0) == 0;
}

bool isDigits(const std::string &text, size_t from, size_t to) {
    if (from >= to) return false;
    for (size_t i = from; i < to; i++) {
        if (text[i] < '0' || text[i] > '9') return false;
    }
    return true;
}

bool ossmAccepts(const std::string &command) {
    static const char *const goTargets[] = {"simplePenetration", "strokeEngine",
                                            "streaming",         "menu",
                                            "restart",           "update",
                                            "pairing",           "warmUp"};
    static const char *const settings[] = {"speed",  "stroke",  "depth", "sensation",
                                           "buffer", "pattern", "force"};
    if (startsWith(command, "go:")) {
        for (const char *target : goTargets) {
            if (command.compare(3, std::string::npos, target) == 0) return true;
        }
        return false;
    }
    if (startsWith(command, "set:")) {
        const size_t colon = command.find(':', 4);
        if (colon == std::string::npos ||
            !isDigits(command, colon + 1, command.size()))
            return false;
        const std::string value = command.substr(colon + 1);
        const long number = std::stol(value);
        if (number < 0 || number > 100 || value != std::to_string(number))
            return false;
        for (const char *setting : settings) {
            if (command.compare(4, colon - 4, setting) == 0) return true;
        }
    }
    return false;
}

void test_set_commands_use_ossm_names() {
    TEST_ASSERT_EQUAL_STRING("set:speed:42",
                             ossm_command::set(Setting::Speed, 42).c_str());
    TEST_ASSERT_EQUAL_STRING("set:stroke:7",
                             ossm_command::set(Setting::Stroke, 7).c_str());
    TEST_ASSERT_EQUAL_STRING("set:depth:100",
                             ossm_command::set(Setting::Depth, 100).c_str());
    TEST_ASSERT_EQUAL_STRING("set:sensation:0",
                             ossm_command::set(Setting::Sensation, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("set:pattern:3",
                             ossm_command::set(Setting::Pattern, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("set:force:30",
                             ossm_command::set(Setting::Force, 30).c_str());
}

void test_set_values_are_clamped_to_what_the_ossm_accepts() {
    // The OSSM ignores out-of-range values instead of clamping them, so a
    // stray encoder value must not turn into a lost command.
    TEST_ASSERT_EQUAL_STRING("set:speed:0",
                             ossm_command::set(Setting::Speed, -1).c_str());
    TEST_ASSERT_EQUAL_STRING("set:speed:100",
                             ossm_command::set(Setting::Speed, 101).c_str());
    TEST_ASSERT_EQUAL_STRING("set:depth:0",
                             ossm_command::set(Setting::Depth, INT_MIN).c_str());
    TEST_ASSERT_EQUAL_STRING("set:depth:100",
                             ossm_command::set(Setting::Depth, INT_MAX).c_str());
}

void test_every_set_command_is_accepted_by_the_ossm() {
    const Setting all[] = {Setting::Speed,     Setting::Stroke,  Setting::Depth,
                           Setting::Sensation, Setting::Pattern, Setting::Force};
    for (Setting setting : all) {
        for (int value = -3; value <= 103; value++) {
            const std::string command = ossm_command::set(setting, value);
            TEST_ASSERT_TRUE_MESSAGE(ossmAccepts(command), command.c_str());
        }
    }
}

void test_go_commands_for_known_modes() {
    const char *modes[] = {"strokeEngine", "simplePenetration", "streaming",
                           "menu",         "restart",           "update",
                           "pairing",      "warmUp"};
    for (const char *mode : modes) {
        const std::string command = ossm_command::go(mode);
        TEST_ASSERT_EQUAL_STRING((std::string("go:") + mode).c_str(),
                                 command.c_str());
        TEST_ASSERT_TRUE_MESSAGE(ossmAccepts(command), command.c_str());
    }
}

void test_go_rejects_unknown_or_malformed_modes() {
    // The OSSM would answer "fail:" (and old firmware fell back to the menu).
    const char *modes[] = {"",          "strokeengine", "strokeEngine ",
                           "menu\n",    "go:menu",      "stroke Engine",
                           "streaming:1", "warmup",      "warmUpMode"};
    for (const char *mode : modes) {
        TEST_ASSERT_TRUE_MESSAGE(ossm_command::go(mode).empty(), mode);
    }
    const std::string oversized(600, 'a');
    TEST_ASSERT_TRUE(ossm_command::go(oversized).empty());
}

void test_force_limit_the_ossm_sets_on_entering_a_mode() {
    // Off in the regular modes, gentle in Warm Up Mode.
    TEST_ASSERT_EQUAL(100, ossm_command::forceOnEntry("strokeEngine"));
    TEST_ASSERT_EQUAL(100, ossm_command::forceOnEntry("simplePenetration"));
    TEST_ASSERT_EQUAL(100, ossm_command::forceOnEntry("streaming"));
    TEST_ASSERT_EQUAL(30, ossm_command::forceOnEntry("warmUp"));
    TEST_ASSERT_EQUAL(ossm_command::kForceOff, ossm_command::forceOnEntry(""));
}

void assertEntrySettings(const char *mode, int speed, int stroke, int depth,
                         int sensation, int force) {
    const ossm_command::EntrySettings entry = ossm_command::settingsOnEntry(mode);
    TEST_ASSERT_EQUAL_MESSAGE(speed, entry.speed, mode);
    TEST_ASSERT_EQUAL_MESSAGE(stroke, entry.stroke, mode);
    TEST_ASSERT_EQUAL_MESSAGE(depth, entry.depth, mode);
    TEST_ASSERT_EQUAL_MESSAGE(sensation, entry.sensation, mode);
    TEST_ASSERT_EQUAL_MESSAGE(force, entry.force, mode);
}

// The values of the OSSM's reset functions (OSSM software/firmware/src/ossm/
// state/actions.cpp). Keep in step.
void test_settings_the_ossm_sets_on_entering_a_mode() {
    // ossmResetSettingsStrokeEngine: speed 0, stroke 50, depth 10,
    // sensation 50, force off.
    assertEntrySettings("strokeEngine", 0, 50, 10, 50, 100);
    // The same reset with session.warmUp: force starts at 30.
    assertEntrySettings("warmUp", 0, 50, 10, 50, 30);
    // ossmResetSettingsSimplePen: speed 0, stroke 0, depth 50, sensation 50.
    assertEntrySettings("simplePenetration", 0, 0, 50, 50, 100);
    // ossmResetSettingsStreaming: speed 0, stroke 50, depth 50, sensation 50.
    assertEntrySettings("streaming", 0, 50, 50, 50, 100);
}

void test_every_mode_starts_stopped() {
    for (const char *mode :
         {"strokeEngine", "warmUp", "simplePenetration", "streaming", ""}) {
        TEST_ASSERT_EQUAL_MESSAGE(0, ossm_command::settingsOnEntry(mode).speed,
                                  mode);
    }
}

// Test Rig 2026-12-03: the RADR showed Depth 80 from an earlier session while
// the OSSM stroked at its entry depth of 10. With the entry settings as the
// RADR's copy, the dial starts where the OSSM is, nothing is written on
// entry, and the first turn of the dial is.
void test_entry_settings_are_not_written_back_until_a_dial_turns() {
    const ossm_command::EntrySettings entry =
        ossm_command::settingsOnEntry("strokeEngine");
    const float depth = entry.depth;
    const int dial = ossm_command::wholePercent(depth);
    TEST_ASSERT_EQUAL(10, dial);
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(dial, depth, false));
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(dial + 1, depth, true));
}

void test_whole_percent_rounds_the_float_setting() {
    TEST_ASSERT_EQUAL(50, ossm_command::wholePercent(50.0f));
    TEST_ASSERT_EQUAL(37, ossm_command::wholePercent(37.4f));
    TEST_ASSERT_EQUAL(38, ossm_command::wholePercent(37.5f));
    TEST_ASSERT_EQUAL(0, ossm_command::wholePercent(0.2f));
    TEST_ASSERT_EQUAL(100, ossm_command::wholePercent(99.6f));
}

void test_a_new_dial_value_is_always_written() {
    // With or without the moved flag (a RAD BLE write has none).
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(51, 50.0f, true));
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(51, 50.0f, false));
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(0, 1.0f, true));
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(100, 99.0f, false));
    // A fraction from the OSSM rounds to another whole percent.
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(37, 37.6f, true));
}

void test_the_same_dial_value_is_not_written_twice() {
    // radr#134: a setter compared the int with the float setting and only
    // cleared the moved flag when they matched, so one detent sent the same
    // set: two or three times. The quarter steps between detents and the
    // second pass over a sent change now send nothing.
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(51, 51.0f, true));
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(51, 51.0f, false));
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(1, 1.0f, true));
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(99, 99.0f, true));
    // A fraction read from the OSSM matches the whole percent on the dial.
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(37, 37.4f, true));
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(38, 37.5f, false));
}

void test_turning_against_an_end_stop_repeats_it() {
    // Turning Speed down at 0 sends the stop again; so does turning a
    // setting up at 100. Without a dial movement nothing is repeated.
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(0, 0.0f, true));
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(0, 0.3f, true));
    TEST_ASSERT_TRUE(ossm_command::shouldWriteSetting(100, 100.0f, true));
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(0, 0.0f, false));
    TEST_ASSERT_FALSE(ossm_command::shouldWriteSetting(100, 100.0f, false));
}

void test_grammar_copy_rejects_what_the_ossm_rejects() {
    // Sanity check of the copied rules themselves.
    const char *rejected[] = {"set:speed:101", "set:speed:-1", "set:speed:050",
                              "set:speed:",    "set:wobble:5", "go:dance",
                              "stream:50",     "SET:speed:5",  ""};
    for (const char *command : rejected) {
        TEST_ASSERT_FALSE_MESSAGE(ossmAccepts(command), command);
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_set_commands_use_ossm_names);
    RUN_TEST(test_set_values_are_clamped_to_what_the_ossm_accepts);
    RUN_TEST(test_every_set_command_is_accepted_by_the_ossm);
    RUN_TEST(test_go_commands_for_known_modes);
    RUN_TEST(test_go_rejects_unknown_or_malformed_modes);
    RUN_TEST(test_force_limit_the_ossm_sets_on_entering_a_mode);
    RUN_TEST(test_settings_the_ossm_sets_on_entering_a_mode);
    RUN_TEST(test_every_mode_starts_stopped);
    RUN_TEST(test_entry_settings_are_not_written_back_until_a_dial_turns);
    RUN_TEST(test_whole_percent_rounds_the_float_setting);
    RUN_TEST(test_a_new_dial_value_is_always_written);
    RUN_TEST(test_the_same_dial_value_is_not_written_twice);
    RUN_TEST(test_turning_against_an_end_stop_repeats_it);
    RUN_TEST(test_grammar_copy_rejects_what_the_ossm_rejects);
    return UNITY_END();
}
