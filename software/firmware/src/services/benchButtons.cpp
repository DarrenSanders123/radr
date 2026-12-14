#include "benchButtons.h"

#ifdef RADR_BENCH_BUTTON_HOOK
#ifndef VERSIONDEV
#error "RADR_BENCH_BUTTON_HOOK presses buttons over serial: development bench builds only"
#endif

#include <Arduino.h>
#include <NimBLEDevice.h>

#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "services/coms.h"
#include "services/encoder.h"
#include "services/lastInteraction.h"
#include "state/remote.h"

namespace benchButtons {
namespace {

// The address picked last, for the bond check in bench-link.
NimBLEAddress picked;

const char* argument(const char* text, const char* name) {
    const size_t length = strlen(name);
    if (strncmp(text, name, length) != 0) return nullptr;
    if (text[length] == '\0') return "";
    return text[length] == ' ' ? text + length + 1 : nullptr;
}

String stateName() {
    String state = "starting";
    if (stateMachine != nullptr)
        stateMachine->visit_current_states(
            [&state](auto current) { state = current.c_str(); });
    return state;
}

void press(const char* which) {
    bool handled = false;
    if (stateMachine == nullptr) {
        Serial.println("RADR_BENCH press not_ready");
        return;
    }
    if (strcmp(which, "left") == 0) {
        setNotIdle("bench_left");
        handled = stateMachine->process_event(left_button_pressed());
    } else if (strcmp(which, "middle") == 0) {
        setNotIdle("bench_middle");
        handled = stateMachine->process_event(middle_button_pressed());
    } else if (strcmp(which, "right") == 0) {
        setNotIdle("bench_right");
        right_button_pressed event;
        event.byHand = true;
        handled = stateMachine->process_event(event);
    } else {
        Serial.println("RADR_BENCH press unknown");
        return;
    }
    Serial.printf("RADR_BENCH press %s %s\n", which, handled ? "handled" : "ignored");
}

void pick(const char* address) {
    const auto devices = getDiscoveredDevices();
    for (size_t index = 0; index < devices.size(); ++index) {
        const std::string found = devices[index].advertisement.getAddress().toString();
        if (strcasecmp(found.c_str(), address) != 0) continue;
        picked = devices[index].advertisement.getAddress();
        rightEncoder.setEncoderValue(static_cast<long>(index));
        Serial.printf("RADR_BENCH pick %u of %u\n", static_cast<unsigned>(index),
                      static_cast<unsigned>(devices.size()));
        return;
    }
    Serial.printf("RADR_BENCH pick none of %u\n", static_cast<unsigned>(devices.size()));
}

void link() {
    const Device* current = device;
    const int check = current ? static_cast<int>(current->lastLinkCheck()) : -1;
    const bool share = current != nullptr && current->isConnected && current->canShareWiFi();
    const bool bonded = !picked.isNull() && NimBLEDevice::isBonded(picked);
    Serial.printf("RADR_BENCH link state=%s check=%d connected=%d share=%d bonded=%d bonds=%d\n",
                  stateName().c_str(), check, current != nullptr && current->isConnected,
                  share, bonded, NimBLEDevice::getNumBonds());
}

// What the RAD BLE state.disconnect target does: the control page leaves
// for the main menu and the link is closed.
void disconnectDevice() {
    if (stateMachine == nullptr || device == nullptr) {
        Serial.println("RADR_BENCH disconnect none");
        return;
    }
    const bool handled = stateMachine->process_event(disconnected_event{});
    Serial.printf("RADR_BENCH disconnect %s\n", handled ? "handled" : "ignored");
}

}  // namespace

bool command(const char* text) {
    if (const char* value = argument(text, "bench-dial")) {
        const long position = strtol(value, nullptr, 10);
        rightEncoder.setEncoderValue(position);
        Serial.printf("RADR_BENCH dial %ld\n", position);
    } else if (const char* which = argument(text, "bench-press")) {
        press(which);
    } else if (const char* address = argument(text, "bench-pick")) {
        pick(address);
    } else if (argument(text, "bench-link")) {
        link();
    } else if (argument(text, "bench-disconnect")) {
        disconnectDevice();
    } else {
        return false;
    }
    return true;
}

}  // namespace benchButtons
#endif
