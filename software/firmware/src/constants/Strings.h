#ifndef STRINGS_H
#define STRINGS_H

#include "Arduino.h"

static const char DEVICE_SEARCH_TITLE[] PROGMEM = "Device Search";
static const char DEVICE_SEARCH_DESCRIPTION[] PROGMEM =
    "Searching for nearby devices...";

static const char DEVICE_STOP_TITLE[] PROGMEM = "Device Stopped";
static const char DEVICE_STOP_DESCRIPTION[] PROGMEM =
    "Your device has been stopped and reset to default play settings; but it's "
    "still connected.";

static const char GO_BACK[] PROGMEM = "Back";
static const char GO_HOME[] PROGMEM = "Home";
static const char CANCEL_STRING[] PROGMEM = "Cancel";
static const char RETRY_STRING[] PROGMEM = "Retry";
static const char SELECT_STRING[] PROGMEM = "Select";

// MENUS

static const char EMPTY_STRING[] PROGMEM = "";
static const char DEFAULT_OSSM_PATTERN_NAME[] PROGMEM = "Simple Stroke";

static const char OSSM_CONTROLLER_NAME[] PROGMEM = "Device Search";
static const char SETTINGS_NAME[] PROGMEM = "Settings";
static const char SLEEP_NAME[] PROGMEM = "Sleep";

static const char GO_BACK_NAME[] PROGMEM = "Go Back";
static const char WIFI_SETTINGS_NAME[] PROGMEM = "WiFi Settings";
static const char PAIRING_NAME[] PROGMEM = "Pairing";
static const char BLE_PAIRING_NAME[] PROGMEM = "Bluetooth Pairing";
static const char BLE_FORGET_NAME[] PROGMEM = "Forget Bluetooth";
#ifdef FLEET_SERVER
static const char UPDATE_NAME[] PROGMEM = "Check for updates";
#else
static const char UPDATE_NAME[] PROGMEM = "Update Device";
#endif
static const char RESTART_NAME[] PROGMEM = "Restart Device";
static const char DEEP_SLEEP_NAME[] PROGMEM = "Sleep";

static const char WIFI_SETTINGS_TITLE[] PROGMEM = "WiFi Settings";
// Followed by the setup network's password, which changes every time
// (services/setupPortalPolicy.h).
static const char WIFI_SETTINGS_DESCRIPTION[] PROGMEM =
    "Scan the code, or join 'RADR Setup' with this password:\n";

static const char WIFI_CONNECTED_TITLE[] PROGMEM = "Wi-Fi Connected";
static const char WIFI_CONNECTED_DESCRIPTION[] PROGMEM =
    "Your OSSM Remote is now connected to WiFi.";

static const char UPDATING_TITLE[] PROGMEM = "Updating";
#ifdef FLEET_SERVER
static const char UPDATING_DESCRIPTION[] PROGMEM =
    "Restarting to check\n" FLEET_HOST "\nfor new firmware...";
#else
static const char UPDATING_DESCRIPTION[] PROGMEM = "Checking for updates...";
#endif

#endif
