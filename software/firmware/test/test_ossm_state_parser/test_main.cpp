#include <unity.h>

#include <string>
#include <vector>

#include "ossm_peripheral_text.h"
#include "devices/researchAndDesire/ossm/ossm_state_parser.hpp"

static bool parse(const char *json, OssmStateInfo &out) {
    return parseOssmState(json, std::strlen(json), out);
}

void test_parses_base_state_without_optional_fields() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(
        R"({"timestamp":1,"state":"menu.idle","speed":0,"stroke":50,"sensation":50,"depth":10,"buffer":100,"pattern":0,"position":0.00,"sessionId":"x"})",
        info));
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
    TEST_ASSERT_TRUE(info.error.empty());
    TEST_ASSERT_TRUE(info.pairingCode.empty());
    TEST_ASSERT_FALSE(info.isPaired);
}

void test_parses_update_failure() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"update.failed","error":"low-memory"})", info));
    TEST_ASSERT_EQUAL_STRING("update.failed", info.state.c_str());
    TEST_ASSERT_EQUAL_STRING("low-memory", info.error.c_str());
}

void test_parses_pairing_fields() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"pairing.idle","pairingCode":"AB12CD"})", info));
    TEST_ASSERT_EQUAL_STRING("AB12CD", info.pairingCode.c_str());
    TEST_ASSERT_FALSE(info.isPaired);
    TEST_ASSERT_TRUE(parse(R"({"state":"pairing.success.idle","isPaired":true})", info));
    TEST_ASSERT_TRUE(info.isPaired);
}

void test_parses_target_version() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"update.available","targetVersion":"1.0.58"})", info));
    TEST_ASSERT_EQUAL_STRING("1.0.58", info.targetVersion.c_str());
    TEST_ASSERT_TRUE(parse(R"({"state":"update.idle"})", info));
    TEST_ASSERT_TRUE(info.targetVersion.empty());
}

void test_older_firmware_has_no_hat_and_no_force_limit() {
    OssmStateInfo info;
    info.hat = true;
    info.force = 12;
    TEST_ASSERT_TRUE(parse(
        R"({"timestamp":1,"state":"strokeEngine.idle","speed":0,"stroke":50,"sensation":50,"depth":10,"buffer":100,"pattern":0})",
        info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
}

void test_parses_hat_and_force_limit() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"strokeEngine.idle","hat":true,"force":30})", info));
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(30, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu.idle","hat":false,"force":100})", info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu.idle","hat":true,"force":0})", info));
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(0, info.force);
    // A HAT whose limit is not reported is not limiting.
    TEST_ASSERT_TRUE(parse(R"({"state":"menu.idle","hat":true})", info));
    TEST_ASSERT_TRUE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
}

void test_hat_and_force_limit_of_the_wrong_type_or_range() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":"true","force":"30"})", info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":1,"force":null})", info));
    TEST_ASSERT_FALSE(info.hat);
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":true,"force":250})", info));
    TEST_ASSERT_EQUAL(100, info.force);
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","hat":true,"force":-4})", info));
    TEST_ASSERT_EQUAL(0, info.force);
}

void test_rejects_garbage_and_missing_state() {
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parse("not json", info));
    TEST_ASSERT_FALSE(parse(R"({"speed":10})", info));
    TEST_ASSERT_FALSE(parse("ok:go:update", info));
}

void test_state_prefix_helper() {
    TEST_ASSERT_TRUE(ossmStateStartsWith("update.installing", "update"));
    TEST_ASSERT_TRUE(ossmStateStartsWith("pairing.success.idle", "pairing"));
    TEST_ASSERT_FALSE(ossmStateStartsWith("menu.idle", "update"));
}

void test_error_reasons_are_user_text() {
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("wifi")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("low-memory")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("check-failed")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("install-failed")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("pairing-failed")));
    TEST_ASSERT_NOT_EQUAL(0, std::strlen(ossmErrorReason("something-new")));
}

void test_pairing_info_fields() {
    const std::string info = "AA:BB:CC:DD:EE:FF;ESP32;1;0123456789abcdef0123456789abcdef;1.2.3";
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:FF", pairingInfoField(info, 0).c_str());
    TEST_ASSERT_EQUAL_STRING("1.2.3", pairingInfoField(info, 4).c_str());
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField(info, 9).c_str());
    TEST_ASSERT_TRUE(pairingInfoHasWifi(info));
    TEST_ASSERT_FALSE(pairingInfoHasWifi("AA;ESP32;0;md5;1.0.0"));
    TEST_ASSERT_FALSE(pairingInfoHasWifi(""));
}

void test_rejects_truncated_state() {
    const char *full = R"({"state":"strokeEngine.idle","speed":10,"error":"wifi"})";
    OssmStateInfo info;
    for (size_t cut = 0; cut < std::strlen(full); cut++) {
        TEST_ASSERT_FALSE(parseOssmState(full, cut, info));
    }
    TEST_ASSERT_TRUE(parseOssmState(full, std::strlen(full), info));
}

void test_rejects_wrong_types() {
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parse(R"({"state":5})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":null})", info));
    TEST_ASSERT_FALSE(parse(R"(["state","menu"])", info));
    TEST_ASSERT_FALSE(parse("", info));
    TEST_ASSERT_TRUE(parse(R"({"state":"menu","isPaired":"true","error":7,"pairingCode":false})", info));
    TEST_ASSERT_FALSE(info.isPaired);
    TEST_ASSERT_TRUE(info.error.empty());
    TEST_ASSERT_TRUE(info.pairingCode.empty());
}

void test_parses_unterminated_buffer_by_length() {
    const char text[] = R"({"state":"homing.forward"})";
    char buffer[sizeof(text) + 4];
    std::memcpy(buffer, text, sizeof(text) - 1);
    std::memset(buffer + sizeof(text) - 1, '}', 5);
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parseOssmState(buffer, sizeof(text) - 1, info));
    TEST_ASSERT_EQUAL_STRING("homing.forward", info.state.c_str());
}

static std::string stateWith(const std::string &field, const std::string &value) {
    return R"({"state":"pairing.idle",")" + field + R"(":")" + value + R"("})";
}

static bool parses(const std::string &json, OssmStateInfo &info) {
    return parseOssmState(json.data(), json.size(), info);
}

void test_oversized_state_is_rejected() {
    OssmStateInfo info;
    const std::string longest(64, 's');
    TEST_ASSERT_TRUE(parses("{\"state\":\"" + longest + "\"}", info));
    TEST_ASSERT_EQUAL(64, info.state.size());
    const std::string big(3000, 's');
    info.state = "menu.idle";
    TEST_ASSERT_FALSE(parses("{\"state\":\"" + big + "\",\"extra\":[1,2,3]}", info));
    TEST_ASSERT_FALSE(parses("{\"state\":\"" + std::string(65, 's') + "\"}", info));
    // A rejected state leaves the last one.
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
}

void test_state_names_from_the_ossm_are_accepted() {
    OssmStateInfo info;
    for (const char *name : {"menu.idle", "pairing.success.idle", "update.installing",
                             "simplePenetration.preflight", "strokeEngine.pattern",
                             "error.idle", "homing.forward", "warmUp_1-2"}) {
        const std::string json = std::string(R"({"state":")") + name + R"("})";
        TEST_ASSERT_TRUE_MESSAGE(parses(json, info), name);
        TEST_ASSERT_EQUAL_STRING(name, info.state.c_str());
    }
}

void test_state_names_with_other_characters_are_rejected() {
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parse(R"({"state":""})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"menu idle"})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"menu\nidle"})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"menu:idle"})", info));
    TEST_ASSERT_FALSE(parse(R"({"state":"men\u00fc"})", info));
}

void test_accepts_dashboard_pairing_codes() {
    // The dashboard's codes: 6 characters of [0-9A-F] with 0, 1 and L
    // replaced by X (rad-app api/ossm/auth).
    OssmStateInfo info;
    for (const char *code : {"A3F9XC", "XXXXXX", "234567", "BCDEFX", "ABCD", "ABCDEFGH2345"}) {
        TEST_ASSERT_TRUE_MESSAGE(parses(stateWith("pairingCode", code), info), code);
        TEST_ASSERT_EQUAL_STRING(code, info.pairingCode.c_str());
    }
}

void test_rejects_states_with_a_malformed_pairing_code() {
    OssmStateInfo info;
    info.pairingCode = "A3F9XC";
    for (const std::string &code :
         {std::string("ABC"), std::string("ABCDEFGH23456"), std::string(25, 'A'),
          std::string(150, 'A'), std::string(400, 'A'), std::string("abc123"),
          std::string("ABC 23"), std::string("ABC-23"), std::string("AB&C23"),
          std::string("ABC/23"), std::string("ABC?23"), std::string("ABC%23"),
          std::string("ABC\\n23"), std::string("ABC\\u00c923")}) {
        TEST_ASSERT_FALSE_MESSAGE(parses(stateWith("pairingCode", code), info),
                                  code.c_str());
    }
    TEST_ASSERT_EQUAL_STRING("A3F9XC", info.pairingCode.c_str());
    // An empty code or one that is not a string is no code.
    TEST_ASSERT_TRUE(parses(stateWith("pairingCode", ""), info));
    TEST_ASSERT_TRUE(info.pairingCode.empty());
    TEST_ASSERT_TRUE(parse(R"({"state":"pairing.idle","pairingCode":123456})", info));
    TEST_ASSERT_TRUE(info.pairingCode.empty());
}

void test_accepts_firmware_versions() {
    OssmStateInfo info;
    const std::string longest = "1.0.0-" + std::string(26, 'a');
    TEST_ASSERT_EQUAL(32, longest.size());
    for (const std::string &version :
         {std::string("1.0.78"), std::string("10.20.30"), std::string("1.0.77-rc.1"),
          std::string("1.0.77+build.5"), std::string("1.0.77-rc.1+build.5"), longest}) {
        TEST_ASSERT_TRUE_MESSAGE(parses(stateWith("targetVersion", version), info),
                                 version.c_str());
        TEST_ASSERT_EQUAL_STRING(version.c_str(), info.targetVersion.c_str());
    }
}

void test_rejects_states_with_a_malformed_version() {
    OssmStateInfo info;
    for (const std::string &version :
         {"1.0.0-" + std::string(27, 'a'), "1.0.0-" + std::string(300, 'a'),
          std::string("123456789012345.1234567890.123456"), std::string("1.0"),
          std::string("v1.0.0"), std::string("1..0"), std::string("1.0.0.0"),
          std::string("1.0.0-"), std::string("1.0.0+"), std::string("1.0.0-a b"),
          std::string("1.0.0-rc_1"), std::string("1.0.0-\\u00e9")}) {
        TEST_ASSERT_FALSE_MESSAGE(parses(stateWith("targetVersion", version), info),
                                  version.c_str());
    }
}

void test_rejects_states_with_a_malformed_error_code() {
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parses(stateWith("error", "install-failed"), info));
    TEST_ASSERT_EQUAL_STRING("install-failed", info.error.c_str());
    TEST_ASSERT_TRUE(parses(stateWith("error", std::string(32, 'e')), info));
    TEST_ASSERT_FALSE(parses(stateWith("error", std::string(33, 'e')), info));
    TEST_ASSERT_FALSE(parses(stateWith("error", std::string(500, 'e')), info));
    TEST_ASSERT_FALSE(parses(stateWith("error", "no wifi"), info));
}

static JsonDocument document(const char *json) {
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, json) == DeserializationError::Ok);
    return doc;
}

void test_patterns_from_the_ossm_are_read() {
    JsonDocument doc = document(
        R"([{"name":"Simple Stroke","idx":0},{"name":"Teasing Pounding","idx":1},)"
        R"({"name":"Robo Stroke","idx":2},{"name":"Half'n'Half","idx":3},)"
        R"({"name":"Deeper","idx":4},{"name":"Stop'n'Go","idx":5},{"name":"Insist","idx":6}])");
    const std::vector<OssmPattern> patterns = parseOssmPatterns(doc.as<JsonArrayConst>());
    TEST_ASSERT_EQUAL(7, patterns.size());
    TEST_ASSERT_EQUAL_STRING("Simple Stroke", patterns[0].name.c_str());
    TEST_ASSERT_EQUAL_STRING("Half'n'Half", patterns[3].name.c_str());
    TEST_ASSERT_EQUAL(6, patterns[6].idx);
}

void test_patterns_without_a_valid_name_or_index_are_left_out() {
    const std::string longName(33, 'n');
    const std::string json =
        R"([{"idx":0},{"name":null,"idx":1},{"name":7,"idx":2},{"name":"","idx":3},)"
        R"({"name":")" + longName + R"(","idx":4},{"name":"Tab\there","idx":5},)"
        R"({"name":"Fine","idx":-1},{"name":"Fine","idx":64},{"name":"Fine","idx":"6"},)"
        R"({"name":"Fine","idx":1.5},{"name":"Fine"},"Simple",42,null,[],)"
        R"({"name":"Kept","idx":63}])";
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, json) == DeserializationError::Ok);
    const std::vector<OssmPattern> patterns = parseOssmPatterns(doc.as<JsonArrayConst>());
    TEST_ASSERT_EQUAL(1, patterns.size());
    TEST_ASSERT_EQUAL_STRING("Kept", patterns[0].name.c_str());
    TEST_ASSERT_EQUAL(63, patterns[0].idx);
}

void test_at_most_sixteen_patterns_are_kept() {
    std::string json = "[";
    for (int i = 0; i < 40; i++) {
        if (i > 0) json += ",";
        json += R"({"name":"P)" + std::to_string(i) + R"(","idx":)" + std::to_string(i) + "}";
    }
    json += "]";
    JsonDocument doc;
    TEST_ASSERT_TRUE(deserializeJson(doc, json) == DeserializationError::Ok);
    const std::vector<OssmPattern> patterns = parseOssmPatterns(doc.as<JsonArrayConst>());
    TEST_ASSERT_EQUAL(ossm_text::MAX_PATTERNS, patterns.size());
    TEST_ASSERT_EQUAL_STRING("P15", patterns.back().name.c_str());
}

void test_patterns_that_are_not_an_array_are_none() {
    JsonDocument object = document(R"({"name":"Simple Stroke","idx":0})");
    TEST_ASSERT_EQUAL(0, parseOssmPatterns(object.as<JsonArrayConst>()).size());
    JsonDocument text = document(R"("patterns")");
    TEST_ASSERT_EQUAL(0, parseOssmPatterns(text.as<JsonArrayConst>()).size());
}

void test_pattern_descriptions() {
    TEST_ASSERT_TRUE(ossm_text::isPatternDescription(
        "Modifies length, maintains speed; sensation influences direction."));
    TEST_ASSERT_TRUE(ossm_text::isPatternDescription(std::string(100, 'd').c_str()));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(std::string(101, 'd').c_str()));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(std::string(600, 'd').c_str()));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(""));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription(nullptr));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription("line\nbreak"));
    TEST_ASSERT_FALSE(ossm_text::isPatternDescription("caf\xc3\xa9"));
}

void test_settings_on_connect_are_held_to_range() {
    SettingPercents settings;
    bool hat = true;
    JsonDocument doc = document(
        R"({"state":"strokeEngine.idle","speed":30,"stroke":55.5,"sensation":70,)"
        R"("depth":20,"pattern":3,"hat":true,"force":40})");
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(30, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(55.5, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(70, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(20, settings.depth);
    TEST_ASSERT_EQUAL(3, static_cast<int>(settings.pattern));
    TEST_ASSERT_TRUE(hat);
    TEST_ASSERT_EQUAL_FLOAT(40, settings.force);

    doc = document(
        R"({"state":"strokeEngine.idle","speed":250,"stroke":-5,"sensation":1e300,)"
        R"("depth":-1e300,"pattern":64})");
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(100, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(0, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(100, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(0, settings.depth);
    TEST_ASSERT_EQUAL(3, static_cast<int>(settings.pattern));
    TEST_ASSERT_FALSE(hat);
    TEST_ASSERT_EQUAL_FLOAT(100, settings.force);
}

void test_settings_of_the_wrong_type_keep_their_value() {
    SettingPercents settings;
    settings.speed = 12;
    settings.stroke = 34;
    settings.sensation = 56;
    settings.depth = 78;
    settings.pattern = StrokePatterns::Deeper;
    bool hat = false;
    JsonDocument doc = document(
        R"({"state":"menu.idle","speed":"90","stroke":null,"sensation":[1],)"
        R"("depth":{"v":1},"pattern":-3})");
    TEST_ASSERT_TRUE(applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat));
    TEST_ASSERT_EQUAL_FLOAT(12, settings.speed);
    TEST_ASSERT_EQUAL_FLOAT(34, settings.stroke);
    TEST_ASSERT_EQUAL_FLOAT(56, settings.sensation);
    TEST_ASSERT_EQUAL_FLOAT(78, settings.depth);
    TEST_ASSERT_EQUAL(static_cast<int>(StrokePatterns::Deeper),
                      static_cast<int>(settings.pattern));
}

void test_settings_need_a_valid_state() {
    SettingPercents settings;
    settings.speed = 12;
    bool hat = true;
    for (const char *json : {R"({"speed":90})", R"({"state":5,"speed":90})",
                             R"({"state":"bad state","speed":90})", R"([1,2])"}) {
        JsonDocument doc = document(json);
        TEST_ASSERT_FALSE_MESSAGE(
            applyOssmStateSettings(doc.as<JsonObjectConst>(), settings, hat), json);
    }
    TEST_ASSERT_EQUAL_FLOAT(12, settings.speed);
    TEST_ASSERT_TRUE(hat);
}

void test_garbage_inside_a_long_read_is_rejected() {
    // NimBLE once returned long reads cut short with a garbage tail
    // (device.cpp): the object never closes, so the read is rejected.
    std::string json = R"({"state":"menu.idle","spe)";
    json += std::string("\xff\x00\x13garbage", 10);
    OssmStateInfo info;
    TEST_ASSERT_FALSE(parseOssmState(json.data(), json.size(), info));
}

void test_bytes_after_a_complete_object_are_ignored() {
    // ArduinoJson stops at the end of the first value; what follows a
    // complete object cannot change the parsed fields.
    std::string json = R"({"state":"menu.idle","speed":0})";
    json += std::string("\xff\x00\x13garbage", 10);
    OssmStateInfo info;
    TEST_ASSERT_TRUE(parseOssmState(json.data(), json.size(), info));
    TEST_ASSERT_EQUAL_STRING("menu.idle", info.state.c_str());
}

void test_pairing_info_handles_odd_input() {
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField(";;;;", 2).c_str());
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField("a;b", -1).c_str());
    TEST_ASSERT_EQUAL_STRING("b", pairingInfoField("a;b;", 1).c_str());
    const std::string longInfo(5000, ';');
    TEST_ASSERT_EQUAL_STRING("", pairingInfoField(longInfo, 4000).c_str());
    TEST_ASSERT_FALSE(pairingInfoHasWifi("a;b;11;d"));
    TEST_ASSERT_FALSE(pairingInfoHasWifi("a;b; 1;d"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parses_base_state_without_optional_fields);
    RUN_TEST(test_parses_update_failure);
    RUN_TEST(test_parses_pairing_fields);
    RUN_TEST(test_parses_target_version);
    RUN_TEST(test_older_firmware_has_no_hat_and_no_force_limit);
    RUN_TEST(test_parses_hat_and_force_limit);
    RUN_TEST(test_hat_and_force_limit_of_the_wrong_type_or_range);
    RUN_TEST(test_rejects_garbage_and_missing_state);
    RUN_TEST(test_state_prefix_helper);
    RUN_TEST(test_error_reasons_are_user_text);
    RUN_TEST(test_pairing_info_fields);
    RUN_TEST(test_rejects_truncated_state);
    RUN_TEST(test_rejects_wrong_types);
    RUN_TEST(test_parses_unterminated_buffer_by_length);
    RUN_TEST(test_oversized_state_is_rejected);
    RUN_TEST(test_state_names_from_the_ossm_are_accepted);
    RUN_TEST(test_state_names_with_other_characters_are_rejected);
    RUN_TEST(test_accepts_dashboard_pairing_codes);
    RUN_TEST(test_rejects_states_with_a_malformed_pairing_code);
    RUN_TEST(test_accepts_firmware_versions);
    RUN_TEST(test_rejects_states_with_a_malformed_version);
    RUN_TEST(test_rejects_states_with_a_malformed_error_code);
    RUN_TEST(test_patterns_from_the_ossm_are_read);
    RUN_TEST(test_patterns_without_a_valid_name_or_index_are_left_out);
    RUN_TEST(test_at_most_sixteen_patterns_are_kept);
    RUN_TEST(test_patterns_that_are_not_an_array_are_none);
    RUN_TEST(test_pattern_descriptions);
    RUN_TEST(test_settings_on_connect_are_held_to_range);
    RUN_TEST(test_settings_of_the_wrong_type_keep_their_value);
    RUN_TEST(test_settings_need_a_valid_state);
    RUN_TEST(test_garbage_inside_a_long_read_is_rejected);
    RUN_TEST(test_bytes_after_a_complete_object_are_ignored);
    RUN_TEST(test_pairing_info_handles_odd_input);
    return UNITY_END();
}
