#pragma once

#include <NimBLEDevice.h>

#include <cstdint>

// Pairing this remote, as a Bluetooth central, with a peripheral that shows a
// six-digit code (an OSSM in RAD BLE Paired mode). The person reads the code
// on the peripheral and types it on the remote; nothing answers for them.
//
// Three tasks take part: a device's connection task runs secureConnection()
// between begin() and end(), NimBLE's host task asks for the code
// (requestCode, from the client's onPassKeyEntry), and the state machine
// shows the code page and sends what was typed (submitCode).
namespace linkPairing {

// Connection task, just before secureConnection(): a code request from the
// peripheral now opens the code page.
void begin();

// Connection task, after secureConnection() returned. True when the
// peripheral asked for a code during the attempt.
bool end();

// NimBLE host task. Remembers which link asks and opens the code page; never
// answers by itself. Outside begin()/end() the request is left unanswered and
// the pairing fails.
void requestCode(const NimBLEConnInfo &connInfo);

// State machine: sends the typed code to the link that asked. False when no
// pairing is waiting for one, or it was already answered.
bool submitCode(uint32_t code);

}  // namespace linkPairing
