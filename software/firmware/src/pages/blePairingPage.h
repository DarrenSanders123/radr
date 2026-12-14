#pragma once

#include "pages/TextPages.h"

// Settings > Bluetooth Pairing and Settings > Forget Bluetooth
// (services/blePairing.h).

// Draws the pairing page for the current pairing state: waiting, the code
// to type, paired, failed or closed.
void drawBlePairingPage();

extern const TextPage bleForgetPage;
void drawBleForgetResult(bool forgotten);
