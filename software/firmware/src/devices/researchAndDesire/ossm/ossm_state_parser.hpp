#pragma once

#include <ArduinoJson.h>

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "ossm_peripheral_text.h"
#include "structs/SettingPercents.h"

// Pure helpers for what the OSSM tells us over BLE. No Arduino/NimBLE
// includes so test/test_ossm_state_parser can compile them natively.
//
// Nothing the OSSM sends is trusted: every field is checked for type, length
// and characters (ossm_peripheral_text.h) before the remote keeps it.

// Parsed view of the OSSM state characteristic JSON
// ({"state":"menu.idle",...,"error":"wifi","pairingCode":"AB12","isPaired":true}).
// The optional keys are only present while the OSSM runs a network job.
// "hat" and "force" come from OSSM firmware with the force limit; older
// firmware sends neither.
struct OssmStateInfo {
    std::string state{};
    std::string error{};
    std::string pairingCode{};
    bool isPaired = false;
    std::string targetVersion{};
    bool hat = false;
    int force = 100;
};

// "hat": an OSSM HAT is installed. Absent (older firmware) means none.
inline bool ossmStateHat(JsonObjectConst state) {
    return state["hat"].is<bool>() && state["hat"].as<bool>();
}

// "force": the force limit in percent, 100 for no limit. Absent (older
// firmware) or not a number means no limit.
inline int ossmStateForce(JsonObjectConst state) {
    if (!state["force"].is<int>()) return 100;
    const int force = state["force"].as<int>();
    return force < 0 ? 0 : (force > 100 ? 100 : force);
}

// An optional text field. Absent, not a string or empty reads as "" (OSSM
// firmware leaves out what it does not have); a string `valid` refuses
// makes the whole state invalid.
template <typename Valid>
inline bool readOptionalOssmText(JsonVariantConst value, std::string &out,
                                 Valid valid) {
    out.clear();
    if (!value.is<const char *>()) return true;
    const char *text = value.as<const char *>();
    if (text == nullptr || text[0] == '\0') return true;
    if (!valid(text)) return false;
    out = text;
    return true;
}

// The state name must be a state name; the error code, pairing code and
// target version must each have their real format when present. Anything
// else rejects the whole state and leaves `out` as it was.
inline bool parseOssmState(const char *json, size_t length, OssmStateInfo &out) {
    JsonDocument doc;
    if (deserializeJson(doc, json, length) != DeserializationError::Ok) return false;
    const JsonObjectConst state = doc.as<JsonObjectConst>();
    if (!state["state"].is<const char *>() ||
        !ossm_text::isStateName(state["state"].as<const char *>()))
        return false;
    OssmStateInfo parsed;
    parsed.state = state["state"].as<const char *>();
    if (!readOptionalOssmText(state["error"], parsed.error,
                              ossm_text::isErrorCode) ||
        !readOptionalOssmText(state["pairingCode"], parsed.pairingCode,
                              ossm_text::isPairingCode) ||
        !readOptionalOssmText(state["targetVersion"], parsed.targetVersion,
                              ossm_text::isVersion))
        return false;
    parsed.isPaired = state["isPaired"].is<bool>() && state["isPaired"].as<bool>();
    parsed.hat = ossmStateHat(state);
    parsed.force = ossmStateForce(state);
    out = std::move(parsed);
    return true;
}

// A 0-100 setting from the state; anything but a number keeps `current`.
inline float ossmStatePercent(JsonVariantConst value, float current) {
    if (!value.is<float>()) return current;
    const float percent = value.as<float>();
    if (std::isnan(percent)) return current;
    return percent < 0 ? 0 : (percent > 100 ? 100 : percent);
}

// Takes the settings the OSSM reports in its state characteristic on
// connect. Speed, stroke, sensation and depth are held to 0-100; one that is
// not a number keeps its value, and so does a pattern outside 0-63. False,
// with nothing changed, when the state is not an object with a valid state
// name.
inline bool applyOssmStateSettings(JsonObjectConst state,
                                   SettingPercents &settings, bool &hat) {
    if (state.isNull() || !state["state"].is<const char *>() ||
        !ossm_text::isStateName(state["state"].as<const char *>()))
        return false;
    settings.speed = ossmStatePercent(state["speed"], settings.speed);
    settings.stroke = ossmStatePercent(state["stroke"], settings.stroke);
    settings.sensation = ossmStatePercent(state["sensation"], settings.sensation);
    settings.depth = ossmStatePercent(state["depth"], settings.depth);
    if (state["pattern"].is<int>()) {
        const int pattern = state["pattern"].as<int>();
        if (pattern >= 0 && pattern <= ossm_text::MAX_PATTERN_INDEX)
            settings.pattern = static_cast<StrokePatterns>(pattern);
    }
    hat = ossmStateHat(state);
    settings.force = ossmStateForce(state);
    return true;
}

// One Stroke Engine pattern from the OSSM's patterns characteristic
// ([{"name":"Simple Stroke","idx":0},...]).
struct OssmPattern {
    std::string name;
    int idx = 0;
};

// The patterns the remote can show: an entry needs a printable name of up to
// 32 characters and an integer index of 0-63, or it is left out. At most 16
// are kept. Anything but an array has none.
inline std::vector<OssmPattern> parseOssmPatterns(JsonArrayConst patterns) {
    std::vector<OssmPattern> parsed;
    for (JsonVariantConst entry : patterns) {
        if (parsed.size() == ossm_text::MAX_PATTERNS) break;
        if (!entry["name"].is<const char *>() || !entry["idx"].is<int>()) continue;
        const char *name = entry["name"].as<const char *>();
        const int idx = entry["idx"].as<int>();
        if (!ossm_text::isPatternName(name) || idx < 0 ||
            idx > ossm_text::MAX_PATTERN_INDEX)
            continue;
        parsed.push_back(OssmPattern{name, idx});
    }
    return parsed;
}

inline bool ossmStateStartsWith(const std::string &state, const char *prefix) {
    return std::strncmp(state.c_str(), prefix, std::strlen(prefix)) == 0;
}

// On-screen text for a NetworkStatus::error code reported by the OSSM.
inline const char *ossmErrorReason(const std::string &code) {
    if (code == "wifi") return "The OSSM is not connected to Wi-Fi.";
    if (code == "low-memory") return "The OSSM is low on memory. Restart it and try again.";
    if (code == "check-failed") return "The OSSM could not reach the update server.";
    if (code == "install-failed") return "The OSSM could not install the update.";
    if (code == "pairing-failed") return "The OSSM could not reach the dashboard.";
    if (code.empty()) return "The OSSM reported an error.";
    return "The OSSM reported an error.";
}

// Field N of the OSSM pairing characteristic
// "MAC;chipModel;wifiConnected;md5;version[;efuseMacHex]".
inline std::string pairingInfoField(const std::string &data, int fieldIndex) {
    int currentField = 0;
    size_t fieldStart = 0;
    for (size_t i = 0; i <= data.size(); i++) {
        if (i == data.size() || data[i] == ';') {
            if (currentField == fieldIndex) {
                return data.substr(fieldStart, i - fieldStart);
            }
            currentField++;
            fieldStart = i + 1;
        }
    }
    return "";
}

inline bool pairingInfoHasWifi(const std::string &data) {
    return pairingInfoField(data, 2) == "1";
}
