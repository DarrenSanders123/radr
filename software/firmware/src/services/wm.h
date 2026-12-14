#ifndef LOCKBOX_WM_H
#define LOCKBOX_WM_H

#include "WiFiManager.h"

extern WiFiManager wm;
extern SemaphoreHandle_t wmMutex;

void initWM();

// The Wi-Fi setup portal (setupPortalPolicy.h). A page that shows it calls
// prepareSetupPortal before drawing, so the screen and the access point use
// the same new password, then startSetupPortal; it calls stopSetupPortal when
// it is left. A portal that closes by itself (no browser for
// setupPortal::IDLE_TIMEOUT_S, Exit in the browser, or a failed start) sends
// wifi_portal_closed to the state machine.
void prepareSetupPortal();
const char *setupPortalPassword();
String setupPortalQrValue();
void startSetupPortal();
void stopSetupPortal();

// Runs the portal's web and DNS servers; called from the button task.
void serviceSetupPortal();

#endif  // LOCKBOX_WM_H
