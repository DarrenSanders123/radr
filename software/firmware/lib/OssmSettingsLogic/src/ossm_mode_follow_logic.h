#pragma once

#include <ArduinoJson.h>

#include <string>

#include "ossm_peripheral_text.h"

// Keeps a connected OSSM in the mode the RADR asked for.
//
// The OSSM ignores a mode request (go:strokeEngine, go:simplePenetration,
// go:streaming) while it homes, and a request that finds it unhomed starts a
// home. Either way the home ends in the OSSM menu: the OSSM never enters a
// mode on its own after homing. A RADR that connected during homing, or asked
// for a mode on an unhomed OSSM, would otherwise show its control screen
// while the OSSM sits in its menu and ignores the knobs.
//
// No hardware dependencies, so it is tested natively.
namespace ossm_mode_follow {

// The follower gives up after this long. Two homing passes may take up to
// 40 s each before the OSSM reports a homing error.
constexpr uint32_t kFollowMs = 150000;
// Mode requests sent while the OSSM is out of homing and not yet in the mode.
constexpr int kMaxRequests = 3;
// First state check after a mode request.
constexpr uint32_t kStartDelayMs = 1500;
// Polling interval while the OSSM homes.
constexpr uint32_t kHomingPollMs = 700;
// Time the OSSM gets to act on a request before it is checked again.
constexpr uint32_t kRequestSettleMs = 500;

enum class Step {
    Ready,          // the OSSM is in the wanted mode
    WaitForHoming,  // the OSSM is homing (or about to): ask again afterwards
    Request,        // send the mode request
    GiveUp,         // stop following
};

inline bool startsWith(const std::string &text, const char *prefix) {
    return text.rfind(prefix, 0) == 0;
}

/// True while the OSSM homes. "idle" is its boot state just before homing
/// starts.
inline bool isHoming(const std::string &state) {
    return state == "idle" || startsWith(state, "homing");
}

/// True when a mode request must never be sent to an OSSM in `state`. A mode
/// request is a press of the OSSM's button. On the error page the first
/// press opens help and the second restarts the OSSM (two picks from the
/// RADR menu restarted an OSSM on both test rigs, 2026-12-09); on the
/// "update available" page a press starts the install. The two update
/// result pages ("no update", "update failed") are the exception: a press
/// there only goes back to the menu, which is where a mode is asked for.
inline bool neverPress(const std::string &state) {
    if (state == "update.idle" || state == "update.failed") return false;
    return startsWith(state, "error") || startsWith(state, "update") ||
           startsWith(state, "restart");
}

/// True when an OSSM in `state` is in `mode`. Warm Up Mode ("warmUp") is
/// Stroke Engine with a force limit and runs in the Stroke Engine states, so
/// it is asked for with go:warmUp and reached when the OSSM reports
/// strokeEngine.
inline bool inMode(const std::string &state, const std::string &mode) {
    if (mode.empty()) return false;
    return startsWith(state, mode == "warmUp" ? "strokeEngine" : mode.c_str());
}

/// Next step for an OSSM in `state` when the RADR wants `mode`
/// ("strokeEngine", "simplePenetration", "streaming" or "warmUp"; empty for
/// none). `requestsSent` counts requests since `mode` was set.
inline Step next(const std::string &state, const std::string &mode,
                 int requestsSent) {
    if (mode.empty()) return Step::GiveUp;
    if (inMode(state, mode)) return Step::Ready;
    // The OSSM shows an error or an update; never press through it from
    // here (see neverPress).
    if (neverPress(state)) return Step::GiveUp;
    if (isHoming(state)) return Step::WaitForHoming;
    if (requestsSent >= kMaxRequests) return Step::GiveUp;
    return Step::Request;
}

enum class ConnectAction {
    None,        // send no mode request now
    PressOnce,   // one request; the follower asks again if it is lost
    PressTwice,  // OSSM firmware without RAD BLE replies (no follower)
};

/// What the RADR does about `mode` right after connecting, given what it
/// could read of the OSSM's state. A request is a button press: on the error
/// page the first press opens help and the second restarts the OSSM, so an
/// unknown state is never pressed through. While the OSSM homes a press is
/// ignored, and the follower (when `followerAvailable`) asks once homing
/// ends.
inline ConnectAction connectAction(bool stateKnown, const std::string &state,
                                   const std::string &mode,
                                   bool followerAvailable) {
    if (!stateKnown || mode.empty()) return ConnectAction::None;
    if (inMode(state, mode)) return ConnectAction::None;
    if (neverPress(state)) return ConnectAction::None;
    if (isHoming(state)) return ConnectAction::None;
    if (followerAvailable || mode != "strokeEngine")
        return ConnectAction::PressOnce;
    return ConnectAction::PressTwice;
}

// A mode picked from the RADR menu reads the OSSM's state first and waits
// this long for it. The read runs in the state machine, so it is short.
constexpr uint32_t kPickStateReadMs = 800;

enum class PickAction {
    Press,          // send the mode request; the follower asks again if lost
    WaitForHoming,  // send nothing now; the follower asks once homing ends
    AlreadyThere,   // the OSSM is in the mode: send nothing
    Leave,          // error, update or restart page: send nothing
};

/// What the RADR does when the user picks `mode` from its menu, given what it
/// could read of the OSSM's state. Same rules as the follower (next). A
/// state that could not be read is pressed, as before this rule existed: one
/// press alone never restarts an OSSM.
inline PickAction pickAction(bool stateKnown, const std::string &state,
                             const std::string &mode) {
    if (!stateKnown) return PickAction::Press;
    switch (next(state, mode, 0)) {
        case Step::Ready:
            return PickAction::AlreadyThere;
        case Step::WaitForHoming:
            return PickAction::WaitForHoming;
        case Step::Request:
            return PickAction::Press;
        case Step::GiveUp:
            break;
    }
    return PickAction::Leave;
}

// The RADR sends go:menu each time its own menu opens. A state read at most
// this long ago counts as what the OSSM shows now (the follower polls every
// kHomingPollMs while the OSSM homes).
constexpr uint32_t kMenuStateFreshMs = 2000;

/// False only when the OSSM is known to be homing right now. A go:menu sent
/// then cancels the home on OSSM firmware up to 1.0.77 and leaves the
/// machine un-homed in its menu (5 of 5 on the test rig, 2026-12-09), and it
/// is not needed: homing ends in the OSSM menu by itself. In every other
/// case (no state read yet, an old read, any other state) the command is
/// sent, because the OSSM may be in a play mode.
inline bool menuCommandNeeded(bool stateKnown, const std::string &state,
                              uint32_t ageMs) {
    return !(stateKnown && ageMs <= kMenuStateFreshMs && isHoming(state));
}

/// True when the RADR should read the OSSM's state again before deciding
/// about go:menu. The follower reads the state only while a mode is wanted,
/// and opening the RADR menu clears the wanted mode, so the last read grows
/// old while the OSSM is still homing. Without this, the second menu opening
/// during one home (Settings and back) sent go:menu and cancelled the home.
/// Only a last read that said "homing" is worth the round trip.
inline bool menuStateReadNeeded(bool stateKnown, const std::string &state,
                                uint32_t ageMs) {
    return stateKnown && isHoming(state) && ageMs > kMenuStateFreshMs;
}

/// True when an OSSM in `state` runs a play mode with the settings its state
/// reports. A mode's preflight page comes before the mode: the OSSM resets
/// its settings when it leaves that page.
inline bool isPlaying(const std::string &state) {
    static const char *const modes[] = {"strokeEngine", "simplePenetration",
                                        "streaming"};
    static const std::string preflight = ".preflight";
    for (const char *mode : modes) {
        if (!startsWith(state, mode)) continue;
        return state.size() < preflight.size() ||
               state.compare(state.size() - preflight.size(),
                             preflight.size(), preflight) != 0;
    }
    return false;
}

enum class ConnectSettings {
    Keep,              // the OSSM plays with the settings just read
    Entry,             // the OSSM resets them on its way into the mode
    EntryExceptSpeed,  // unknown state: as Entry, but never hide a speed
};

/// Which settings the RADR shows right after connecting. The OSSM resets its
/// settings each time it enters a mode (ossm_command::settingsOnEntry) and
/// the RADR reads them only on connect. An OSSM already playing keeps what
/// was read. Any other one enters the mode from its menu, now or once the
/// follower asks, so the RADR takes the entry settings. With an unknown
/// state the speed is left as it is: showing 0 for an OSSM that is moving
/// would keep Pause from sending the stop (a dial value that did not change
/// is not written).
inline ConnectSettings connectSettings(bool stateKnown,
                                       const std::string &state) {
    if (!stateKnown) return ConnectSettings::EntryExceptSpeed;
    return isPlaying(state) ? ConnectSettings::Keep : ConnectSettings::Entry;
}

/// A pick that finds the OSSM already in the mode takes the settings from
/// the OSSM only when it is past the preflight page. On that page the OSSM
/// still shows the values from before and resets them when it leaves, so
/// the entry values are the right ones.
inline bool pickReadsSettings(PickAction action, const std::string &state) {
    return action == PickAction::AlreadyThere && isPlaying(state);
}

/// State name from a RAD BLE state.read result: {"state":"menu.idle"} or
/// {"state":{"state":"menu.idle",...}}. False when there is none or it is
/// not a state name (ossm_text::isStateName).
inline bool parseStateName(const std::string &resultJson, std::string &state) {
    JsonDocument document;
    if (deserializeJson(document, resultJson) != DeserializationError::Ok)
        return false;
    JsonVariantConst value = document["state"];
    if (value.is<JsonObjectConst>()) value = value["state"];
    if (!value.is<const char *>() ||
        !ossm_text::isStateName(value.as<const char *>()))
        return false;
    state = value.as<const char *>();
    return true;
}

}  // namespace ossm_mode_follow
