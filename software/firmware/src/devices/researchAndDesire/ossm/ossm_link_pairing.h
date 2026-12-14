#pragma once

#include <NimBLEDevice.h>

#include "ossm_link_security.h"

// The remote's side of pairing with an OSSM in RAD BLE Paired mode. Runs on
// the OSSM's connection task (Device::secureLink): no flash access, so it
// keeps the PSRAM stack. NimBLE stores the bond on its host task.
namespace ossm_link {

// The security the OSSM reports in its Protocol Info characteristic, which
// stays readable before pairing. Unknown when the OSSM has none (firmware
// older than RAD BLE) or it cannot be read.
Security readSecurity(NimBLERemoteService *service);

// The link is encrypted with a key from code pairing.
bool isCodePaired(NimBLEClient *client);

// Encrypts the link with the stored bond, or pairs by code when there is
// none (the OSSM shows the code, the person types it on the remote). True
// when the link ends up code-paired. `codeAsked` is set when the OSSM asked
// for a code during the attempt.
bool encryptOrPair(NimBLEClient *client, bool &codeAsked);

}  // namespace ossm_link
