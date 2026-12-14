#pragma once

#include "pages/TextPages.h"

// Pairing this remote with an OSSM by code (OSSM in RAD BLE Paired mode).
// The state machine (machine.h, ossm_link_* states) shows these pages; the
// device's connection task runs the pairing (Device::secureLink,
// services/linkPairing.h).

// The OSSM answers only a paired remote: ask the person to open Bluetooth
// pairing on the OSSM, then press Pair.
extern const TextPage ossmLinkPairPage;
// The same after an attempt that did not finish (wrong code, the OSSM's
// pairing was not open, the link dropped).
extern const TextPage ossmLinkPairRetryPage;
// Pair was pressed: connecting again until the OSSM asks for its code.
extern const TextPage ossmLinkConnectingPage;
// The code was sent; waiting for the OSSM to accept it.
extern const TextPage ossmLinkCheckingPage;

// An OSSM that is not paired with the remote by code (older, open firmware)
// never gets the remote's Wi-Fi password: set up Wi-Fi on the OSSM instead.
extern const TextPage ossmWifiOnOssmPage;

// ossm_link_code: the six digits the OSSM shows, typed with the right
// encoder (digit) and the right button (next / Pair). The left button goes
// back one digit, or cancels on the first.
namespace linkCode {

// on_entry / on_exit of ossm_link_code.
void enter();
void leave();

bool onFirstDigit();
bool onLastDigit();

// Keeps the digit under the cursor and moves to the next one.
void next();
// Moves back one digit.
void back();
// Sends the six digits to the OSSM. False when it no longer asks for them.
bool submit();

}  // namespace linkCode
