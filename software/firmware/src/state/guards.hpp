#include "devices/researchAndDesire/ossm/ossm_state.h"
#include "events.hpp"
#include "pages/linkPairing.h"
#include "pages/ossmSettings.h"
#include "services/bleControl.h"
#include "services/blePairing.h"
#include "services/encoder.h"
#include "tasks/update.h"

// template <typename Event>
// constexpr bool is_valid(const Event &event)
// {
//     return event.valid;
// }

// template <typename Event>
//
template <typename Event>
const auto is_valid = [](const Event &event) {
    ESP_LOGI("TEST", "is_valid");
    return true;
};

template <typename Event = done>
const auto hasFilesystemUpdate =
    [](const Event &event) { return isFilesystemUpdateAvailable; };

template <typename Event = done>
const auto hasSoftwareUpdate =
    [](const Event &event) { return isSoftwareUpdateAvailable; };

// The last self-update step stopped for a reason (see updateFailureReason).
template <typename Event = done>
const auto updateFailed =
    [](const Event &event) { return !updateFailureReason.isEmpty(); };

// The right button was pressed on the remote itself (see events.hpp).
const auto pressedByHand =
    [](const right_button_pressed &event) { return event.byHand; };

template <typename Event = right_button_pressed>
const auto isOnline =
    [](const Event &event) { return WiFi.status() == WL_CONNECTED; };

template <typename Event = right_button_pressed>
auto isOption = [](MenuItemE value) {
    return [value](const Event &event) -> bool {
        auto currentOption = rightEncoder.readEncoder();
        auto indexOfValue = -1;

        for (int i = 0; i < activeMenuCount; i++) {
            if (activeMenu->at(i).id == value) {
                indexOfValue = i;
                break;
            }
        }

        bool result = currentOption == indexOfValue;
        return result;
    };
};

template <typename Event = right_button_pressed>
auto hasDeviceMenu = [](const Event &event) -> bool {
    return device != nullptr && device->menu.size() > 0;
};
const auto hasDeviceSettingsMenu = []() -> bool {
    return device != nullptr && device->settingsMenu.size() > 0;
};

const auto isPaused = []() -> bool {
    return device != nullptr && device->isPaused;
};

const auto canOpenSettings = []() -> bool {
    return device != nullptr && device->canOpenSettings();
};

const auto hasMachineSettings = []() -> bool {
    return device != nullptr && device->hasMachineSettings();
};

const auto isOssmSettingFieldSelected = []() -> bool {
    return ossmSettings::isFieldSelected();
};

const auto ossmSettingsUnsupported = []() -> bool {
    return ossmSettings::isUnsupported();
};

const auto hasPendingOssmSettings = []() -> bool {
    return ossmSettings::hasPending();
};

const auto ossmSettingEditLeavesPending = []() -> bool {
    return ossmSettings::editLeavesPending();
};

const auto canRestartOssmSettings = []() -> bool {
    return ossmSettings::canRestart();
};

const auto ossmSettingsSaved = []() -> bool {
    return ossmSettings::saveSucceeded();
};

// The Bluetooth control prompt has been on screen long enough to answer.
const auto isBleConsentArmed = []() -> bool { return bleConsentPromptArmed(); };

// The Bluetooth Pairing page shows "closed" (services/blePairing.h).
const auto isBlePairingClosed = []() -> bool {
    return blePairingView().status == ble_pairing::Status::Closed;
};

const auto isConnected = []() -> bool {
    return device != nullptr && device->isConnected;
};

// A connected_event belongs to the current, connected device. One from a
// connection task whose device was destroyed meanwhile is stale.
const auto isCurrentConnection = [](const connected_event &event) -> bool {
    return device != nullptr && device->isConnected &&
           (event.source == nullptr || event.source == device);
};

// --- Pairing the remote with a peripheral by code (pages/linkPairing.h)

// The pairing request comes from the current device's connection task.
const auto isCurrentPairingRequest =
    [](const link_pairing_needed_event &event) -> bool {
    return device != nullptr && event.source == device;
};

// A pairing attempt was made and did not finish.
const auto isPairingRetry = [](const link_pairing_needed_event &event) -> bool {
    return event.afterFailure;
};

const auto linkCodeOnFirstDigit = []() -> bool {
    return linkCode::onFirstDigit();
};

const auto linkCodeOnLastDigit = []() -> bool {
    return linkCode::onLastDigit();
};

// The connected device may be sent this remote's Wi-Fi password: only an
// OSSM paired with the remote by code (Device::canShareWiFi).
const auto canShareDeviceWifi = []() -> bool {
    return device != nullptr && device->canShareWiFi();
};

const auto isSimplePenetrationMode = []() -> bool {
    return device != nullptr && device->isInSimplePenetrationMode();
};

// --- OSSM network jobs (pairing / update run on the OSSM, observed over BLE)

// The OSSM is in exactly this state (SML leaf name, e.g. "update.idle").
template <typename Event = ossm_state_event>
auto ossmInState = [](const char *state) {
    return [state](const Event &event) -> bool {
        const OssmObservedState observed = getOssmObservedState();
        return observed.valid && observed.info.state == state;
    };
};

// The OSSM is checking for or installing a firmware update.
template <typename Event = ossm_state_event>
const auto ossmUpdateRunning = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && (observed.info.state == "update.checking" ||
                              observed.info.state == "update.installing");
};

// The OSSM reports a state that is no longer an update one (it finished or
// gave up without restarting).
template <typename Event = ossm_state_event>
const auto ossmLeftUpdate = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && !ossmStateStartsWith(observed.info.state, "update");
};

// Pairing finished: the OSSM is in its pairing flow and reports isPaired.
template <typename Event = ossm_state_event>
const auto ossmPairingDone = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && observed.info.isPaired &&
           ossmStateStartsWith(observed.info.state, "pairing");
};

// The OSSM gave up pairing and reported why.
template <typename Event = ossm_state_event>
const auto ossmPairingFailed = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && observed.info.state == "pairing.failed";
};

// The OSSM has a claim code to show.
template <typename Event = ossm_state_event>
const auto ossmPairingCodeReady = [](const Event &event) -> bool {
    const OssmObservedState observed = getOssmObservedState();
    return observed.valid && !observed.info.pairingCode.empty() &&
           ossmStateStartsWith(observed.info.state, "pairing");
};
