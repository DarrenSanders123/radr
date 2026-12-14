#pragma once

#include <stdint.h>

// Bluetooth control needs a person's approval on the RADR. Any app in range
// can hold the RAD BLE control lease, so the lease alone never lets an app
// press buttons, turn dials, move between screens or change what the
// connected device does: the RADR asks "Allow Bluetooth control?" on screen
// and the approval lasts as long as that one lease. The decisions are in
// lib/BleControlGuard (tested natively); this is the device side.

struct BleConsentAnswer {
    bool allowed;
    const char *code;     // RAD BLE error code when not allowed
    const char *message;  // shown by the app
};

// For every operation that is not read-only, before the RADR acts on it.
// Opens the prompt when the RADR rests on its main menu, settings or device
// list with the screen awake.
BleConsentAnswer checkBleControlConsent(const char *operation, uint32_t lease);

// An approved lease is held right now (direct OTA, restart, status icon).
bool bleControlApproved();

// The lease ended: released, expired, or its app disconnected.
void onBleControlLeaseEnded();

// Each request may raise speed, stroke, depth or a dial by a few points
// only (lib/BleControlGuard/src/remote_raise_limit.h). Returns the value to
// apply; `limited` says whether it differs from the request.
enum class BleRaiseControl : uint8_t { Speed, Stroke, Depth, RightDial, Count };
int limitBleRaise(BleRaiseControl control, int current, int requested,
                  bool &limited);

// State machine side of the prompt (state/machine.h).
bool bleConsentPromptArmed();
void allowBleControlFromPrompt();
void declineBleControlFromPrompt();
void startBleConsentTimeout();
void cancelBleConsentTimeout();
