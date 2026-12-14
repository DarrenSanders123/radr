#ifndef OSSM_REMOTE_STATE_H
#define OSSM_REMOTE_STATE_H
#include "actions.hpp"
#include "boost/sml.hpp"
#include "events.hpp"
#include "guards.hpp"
#include "pages/controller.h"
#include "tasks/update.h"

namespace sml = boost::sml;

struct ossm_remote_state {
    auto operator()() const {
        using namespace sml;
        using namespace actions;

        return make_transition_table(
            // clang-format off
            *"init"_s + event<done> = "device_search"_s,

            "device_search"_s + on_entry<_> / (drawPage(deviceSearchPage), search, []() { setLed(LEDColors::logoBlue, 255, 1500); }),
            "device_search"_s + event<devices_found_event> = "device_list"_s,
            "device_search"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "device_search"_s + event<left_button_pressed> / disconnect = "main_menu"_s,

            "device_list"_s + on_entry<_> / drawDeviceList,
            "device_list"_s + event<right_button_pressed> / selectDevice = "device_connecting"_s,
            "device_list"_s + event<middle_button_pressed> / clearDeviceList = "device_search"_s,
            "device_list"_s + event<left_button_pressed> / (disconnect, clearDeviceList) = "main_menu"_s,
            "device_list"_s + event<ble_consent_requested> / clearDeviceList = "ble_consent"_s,

            "device_connecting"_s + on_entry<_> / drawPage(deviceConnectingPage),
            "device_connecting"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "device_connecting"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "device_connecting"_s + event<disconnected_event> / disconnect = "device_list"_s,
            "device_connecting"_s + event<left_button_pressed> / disconnect = "device_list"_s,
            "device_connecting"_s + event<link_pairing_needed_event>[isCurrentPairingRequest && isPairingRetry] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "device_connecting"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairPage) = "ossm_link_pair"_s,
            "device_connecting"_s + event<passkey_requested_event> = "ossm_link_code"_s,

            // Pairing the remote with an OSSM by code (OSSM in RAD BLE Paired
            // mode, Device::secureLink). The link is dropped while the person
            // opens Bluetooth pairing on the OSSM; Pair connects again and the
            // OSSM shows a code, typed here. Pair and every code digit take
            // only a press of the remote's own button.
            "ossm_link_pair"_s + event<right_button_pressed>[pressedByHand] / startLinkPairing = "ossm_link_connecting"_s,
            "ossm_link_pair"_s + event<left_button_pressed> / disconnect = "device_list"_s,

            "ossm_link_connecting"_s + on_entry<_> / drawPage(ossmLinkConnectingPage),
            "ossm_link_connecting"_s + event<passkey_requested_event> = "ossm_link_code"_s,
            "ossm_link_connecting"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "ossm_link_connecting"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "ossm_link_connecting"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "ossm_link_connecting"_s + event<left_button_pressed> / disconnect = "device_list"_s,

            "ossm_link_code"_s + on_entry<_> / enterLinkCode,
            "ossm_link_code"_s + event<right_button_pressed>[pressedByHand && linkCodeOnLastDigit] / submitLinkCode = "ossm_link_checking"_s,
            "ossm_link_code"_s + event<right_button_pressed>[pressedByHand] / nextLinkDigit,
            "ossm_link_code"_s + event<left_button_pressed>[linkCodeOnFirstDigit] / disconnect = "device_list"_s,
            "ossm_link_code"_s + event<left_button_pressed> / previousLinkDigit,
            "ossm_link_code"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "ossm_link_code"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "ossm_link_code"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "ossm_link_code"_s + boost::sml::on_exit<_> / leaveLinkCode,

            "ossm_link_checking"_s + on_entry<_> / drawPage(ossmLinkCheckingPage),
            "ossm_link_checking"_s + event<connected_event>[isCurrentConnection] = "device_draw_control"_s,
            "ossm_link_checking"_s + event<link_pairing_needed_event>[isCurrentPairingRequest] / drawPage(ossmLinkPairRetryPage) = "ossm_link_pair"_s,
            "ossm_link_checking"_s + event<connected_error_event> / disconnectQuiet = "device_list"_s,
            "ossm_link_checking"_s + event<left_button_pressed> / disconnect = "device_list"_s,

            "main_menu"_s + on_entry<_> / drawMainMenu,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DEVICE_SEARCH)] = "device_search"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::SETTINGS)] = "settings_menu"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DEEP_SLEEP)] = "deep_sleep"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::RESTART)] = "restart"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_STROKE_ENGINE)] / sendStrokeEngine = "device_draw_control"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_WARM_UP)] / sendWarmUp = "device_draw_control"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SIMPLE_PENETRATION)] / sendSimplePenetration = "simple_penetration_control"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_STREAMING)] / sendStreaming = "streaming_screen"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_HELP)] = "ossm_help"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_RESTART)] = "ossm_restart_confirm"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_PAIRING)] = "ossm_pairing"_s,
            "main_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_UPDATE)] = "ossm_update_check"_s,
            "main_menu"_s + event<left_button_pressed>[isConnected && isSimplePenetrationMode] / start = "simple_penetration_control"_s,
            "main_menu"_s + event<left_button_pressed>[isConnected] / start = "device_draw_control"_s,
            "main_menu"_s + event<connected_event>[isCurrentConnection] / start = "device_draw_control"_s,
            "main_menu"_s + event<disconnected_event> / disconnectFromMainMenu,
            "main_menu"_s + event<ble_consent_requested> = "ble_consent"_s,


            "settings_menu"_s + on_entry<_> / drawSettingsMenu,
            "settings_menu"_s + event<left_button_pressed> = "main_menu"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::BACK)] = "main_menu"_s,
            // The Wi-Fi setup portal opens only on a press of the remote's own button.
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::WIFI_SETTINGS) && pressedByHand] = "wmConfig"_s,
#ifdef FLEET_SERVER
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::DASHBOARD)] = "dashboard"_s,
#endif
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::UPDATE) && isOnline<>] = "update"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::UPDATE) && pressedByHand] = "update.wifi"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::RESTART)] = "restart"_s,
            "settings_menu"_s + event<ble_consent_requested> = "ble_consent"_s,
            // Pairing a phone or computer (services/blePairing.h). Both pages open
            // only on a press of the remote's own button, never from Bluetooth.
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::BLE_PAIRING) && pressedByHand] = "ble_pairing"_s,
            "settings_menu"_s + event<right_button_pressed>[isOption<>(MenuItemE::BLE_FORGET) && pressedByHand] = "ble_forget"_s,

            // The pairing window is open while this page shows (two minutes at
            // most); the page shows the code to type, and leaving it closes it.
            "ble_pairing"_s + on_entry<_> / openBlePairing,
            "ble_pairing"_s + event<ble_pairing_changed> / drawBlePairing,
            "ble_pairing"_s + event<right_button_pressed>[isBlePairingClosed && pressedByHand] / openBlePairing,
            "ble_pairing"_s + event<left_button_pressed> = "settings_menu"_s,
            "ble_pairing"_s + boost::sml::on_exit<_> / closeBlePairing,

            "ble_forget"_s + on_entry<_> / drawPage(bleForgetPage),
            "ble_forget"_s + event<right_button_pressed>[pressedByHand] / forgetBlePairings = "ble_forget_done"_s,
            "ble_forget"_s + event<left_button_pressed> = "settings_menu"_s,
            "ble_forget_done"_s + event<left_button_pressed> = "settings_menu"_s,

            // A Bluetooth app asked to control the remote (services/bleControl.h).
            // Only the screens above open this prompt, never a session or a job.
            // Allow takes only a press of the remote's own button (pressedByHand)
            // and ignores presses in the prompt's first second; anything else
            // (Deny, 20 s without an answer, the app's lease ending) refuses.
            "ble_consent"_s + on_entry<_> / (drawPage(bleConsentPage), startBleConsentTimer),
            "ble_consent"_s + event<right_button_pressed>[isBleConsentArmed && pressedByHand] / allowBleControl = "main_menu"_s,
            "ble_consent"_s + event<left_button_pressed> / declineBleControl = "main_menu"_s,
            "ble_consent"_s + event<ble_consent_closed> / declineBleControl = "main_menu"_s,
            "ble_consent"_s + event<disconnected_event> / (declineBleControl, disconnect) = "main_menu"_s,
            "ble_consent"_s + boost::sml::on_exit<_> / cancelBleConsentTimer,



#ifdef FLEET_SERVER
            // The remote's status on the builder's dashboard (fleet builds only).
            "dashboard"_s + on_entry<_> / drawDashboard,
            "dashboard"_s + event<left_button_pressed> = "settings_menu"_s,
            "dashboard"_s + event<right_button_pressed> = "settings_menu"_s,

#endif
#ifdef FLEET_SERVER
            // Restart and check at start-up (see fleetRequestStartupCheck).
            "update"_s + on_entry<_> / (drawPage(updatePage), fleetCheckAtStartup),
#else
            "update"_s + on_entry<_> / (drawPage(updatePage), startTask(updateTask, updateTaskName, &updateTaskHandle)),
#endif
            // Self-update. BLE is torn down inside updateTask, so every outcome
            // ends in a restart (button, or 10 s timer on the result pages).
            "update"_s + event<done> [updateFailed<>] = "update.failed"_s,
            "update"_s + event<done> [hasFilesystemUpdate<>] = "update.filesystem"_s,
            "update"_s + event<done> [hasSoftwareUpdate<>] = "update.software"_s,
            "update"_s + event<done> = "update.uptodate"_s,
            "update"_s + event<task_failed_event> = "update.failed"_s,
            "update.filesystem"_s + on_entry<_> / (drawPage(updateFilesystemPage), startTask(updateFilesystemTask, updateFilesystemTaskName, &updateFilesystemTaskHandle)),
            "update.filesystem"_s + event<done>[updateFailed<>] = "update.failed"_s,
            "update.filesystem"_s + event<done>[hasSoftwareUpdate<>] = "update.software"_s,
            "update.filesystem"_s + event<done> = "update.uptodate"_s,
            "update.filesystem"_s + event<task_failed_event> = "update.failed"_s,
            "update.software"_s + on_entry<_> / (drawPage(updateSoftwarePage), startTask(updateSoftwareTask, updateSoftwareTaskName, &updateSoftwareTaskHandle)),
            "update.software"_s + event<done>[updateFailed<>] = "update.failed"_s,
            "update.software"_s + event<done> = "restart"_s,
            "update.software"_s + event<task_failed_event> = "update.failed"_s,
            "update.uptodate"_s + on_entry<_> / (drawPage(updateUpToDatePage), startAutoRestart),
            "update.uptodate"_s + event<done> = "restart"_s,
            "update.uptodate"_s + event<left_button_pressed> = "restart"_s,
            "update.uptodate"_s + event<right_button_pressed> = "restart"_s,
            "update.uptodate"_s + boost::sml::on_exit<_> / cancelAutoRestart,
            "update.failed"_s + on_entry<_> / (drawUpdateFailed, startAutoRestart),
            "update.failed"_s + event<done> = "restart"_s,
            "update.failed"_s + event<left_button_pressed> = "restart"_s,
            "update.failed"_s + event<right_button_pressed> = "restart"_s,
            "update.failed"_s + boost::sml::on_exit<_> / cancelAutoRestart,

            
            "update.wifi"_s + on_entry<_> / (drawWifiSetupPage, startWiFiPortal),
            "update.wifi"_s + event<left_button_pressed> = "settings_menu"_s,
            "update.wifi"_s + event<wifi_connected>  = "update"_s,
            "update.wifi"_s + event<wifi_portal_closed> = "settings_menu"_s,
            "update.wifi"_s + boost::sml::on_exit<_> / stopWiFiPortal,

            "wmConfig"_s + on_entry<_> / (drawWifiSetupPage, startWiFiPortal),
            "wmConfig"_s + event<left_button_pressed> = "settings_menu"_s,
            "wmConfig"_s + event<wifi_connected> / drawPage(wifiConnectedPage),
            "wmConfig"_s + event<wifi_portal_closed> = "settings_menu"_s,
            "wmConfig"_s + boost::sml::on_exit<_> / stopWiFiPortal,

            "main_menu"_s + event<ossm_state_event>[ossmUpdateRunning<>] = "ossm_update_updating"_s,
            "device_draw_control"_s + event<ossm_state_event>[ossmUpdateRunning<>] = "ossm_update_updating"_s,
            "simple_penetration_control"_s + event<ossm_state_event>[ossmUpdateRunning<>] = "ossm_update_updating"_s,
            "device_draw_control"_s + on_entry<_> / drawControl,
            "device_draw_control"_s + event<right_button_pressed>[hasDeviceMenu<>] = "device_menu"_s,
            "device_draw_control"_s + event<left_button_pressed>[canOpenSettings && hasMachineSettings] / beginOssmSettings = "ossm_settings"_s,
            "device_draw_control"_s + event<left_button_pressed>[canOpenSettings] = "main_menu"_s,
            "device_draw_control"_s + event<left_button_pressed> / showMenuBlocked,
            "device_draw_control"_s + event<middle_button_pressed>[!isPaused] / softPause,
            "device_draw_control"_s + event<middle_button_pressed> / resume,
            "device_draw_control"_s + event<middle_button_long_pressed> / stop = "device_stop"_s,
            "device_draw_control"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "device_menu"_s + on_entry<_> / drawDeviceMenu,
            "device_menu"_s + event<left_button_pressed> = "device_draw_control"_s,
            "device_menu"_s + event<right_button_pressed> / onDeviceMenuItemSelected = "device_draw_control"_s,
            "device_menu"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "device_stop"_s + on_entry<_> / (drawPage(deviceStopPage), stop),
            "device_stop"_s + event<right_button_pressed> / disconnect = "main_menu"_s,
            "device_stop"_s + event<left_button_pressed> / start = "device_draw_control"_s,
            "device_stop"_s + event<middle_button_pressed> / start = "device_draw_control"_s,
            "device_stop"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // SimplePenetration Controller
            "simple_penetration_control"_s + on_entry<_> / drawControl,
            "simple_penetration_control"_s + event<left_button_pressed>[canOpenSettings && hasMachineSettings] / beginOssmSettings = "ossm_settings"_s,
            "simple_penetration_control"_s + event<left_button_pressed>[canOpenSettings] = "main_menu"_s,
            "simple_penetration_control"_s + event<left_button_pressed> / showMenuBlocked,
            "simple_penetration_control"_s + event<middle_button_pressed>[!isPaused] / softPause,
            "simple_penetration_control"_s + event<middle_button_pressed> / resume,
            "simple_penetration_control"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // SimplePenetration Stop (separate from device_stop so resume returns to correct state)
            "simple_penetration_stop"_s + on_entry<_> / (drawPage(deviceStopPage), stop),
            "simple_penetration_stop"_s + event<right_button_pressed> / disconnect = "main_menu"_s,
            "simple_penetration_stop"_s + event<left_button_pressed> / start = "simple_penetration_control"_s,
            "simple_penetration_stop"_s + event<middle_button_pressed> / start = "simple_penetration_control"_s,
            "simple_penetration_stop"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM machine settings (from the control screen's Menu button)
            "ossm_settings"_s + on_entry<_> / enterOssmSettings,
#ifdef FLEET_SERVER
            // A machine whose firmware has no settings to change: the list
            // would only say "Update OSSM", so go straight to the main menu.
            "ossm_settings"_s + event<done>[ossmSettingsUnsupported] = "main_menu"_s,
#endif
            "ossm_settings"_s + event<done> / drawOssmSettings,
            "ossm_settings"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SETTINGS_MAIN_MENU) && hasPendingOssmSettings] = "ossm_settings_confirm"_s,
            "ossm_settings"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SETTINGS_MAIN_MENU)] = "main_menu"_s,
            "ossm_settings"_s + event<right_button_pressed>[isOssmSettingFieldSelected] = "ossm_setting_edit"_s,
            "ossm_settings"_s + event<right_button_pressed>[isOption<>(MenuItemE::OSSM_SETTINGS_INFO)] / retryOssmSettings,
            "ossm_settings"_s + event<left_button_pressed>[hasPendingOssmSettings] = "ossm_settings_confirm"_s,
            "ossm_settings"_s + event<left_button_pressed>[isSimplePenetrationMode] = "simple_penetration_control"_s,
            "ossm_settings"_s + event<left_button_pressed> = "device_draw_control"_s,
            "ossm_settings"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_setting_edit"_s + on_entry<_> / enterOssmSettingEdit,
            "ossm_setting_edit"_s + event<right_button_pressed>[ossmSettingEditLeavesPending] / keepOssmSettingEdit = "ossm_settings_confirm"_s,
            "ossm_setting_edit"_s + event<right_button_pressed> / keepOssmSettingEdit = "ossm_settings"_s,
            "ossm_setting_edit"_s + event<left_button_pressed> = "ossm_settings"_s,
            "ossm_setting_edit"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_settings_confirm"_s + on_entry<_> / enterOssmSettingsConfirm,
            "ossm_settings_confirm"_s + event<right_button_pressed>[canRestartOssmSettings] = "ossm_settings_saving"_s,
            "ossm_settings_confirm"_s + event<middle_button_pressed> = "ossm_settings"_s,
            "ossm_settings_confirm"_s + event<left_button_pressed> / discardOssmSettings = "ossm_settings"_s,
            "ossm_settings_confirm"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_settings_saving"_s + on_entry<_> / (drawPage(ossmSettingsSavingPage), saveOssmSettings),
            "ossm_settings_saving"_s + event<done>[ossmSettingsSaved] / sendOssmRestart = "ossm_restarting"_s,
            "ossm_settings_saving"_s + event<done> / resumeLeftEncoderMonitoring = "ossm_settings_confirm"_s,
            "ossm_settings_saving"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // Streaming Screen
            "streaming_screen"_s + on_entry<_> / drawStreaming,
            "streaming_screen"_s + event<left_button_pressed> = "main_menu"_s,
            "streaming_screen"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM Help
            "ossm_help"_s + on_entry<_> / drawPage(ossmHelpPage),
            "ossm_help"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_help"_s + event<right_button_pressed> = "main_menu"_s,
            "ossm_help"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM Restart
            "ossm_restart_confirm"_s + on_entry<_> / drawPage(ossmRestartConfirmPage),
            "ossm_restart_confirm"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_restart_confirm"_s + event<right_button_pressed> / sendOssmRestart = "ossm_restarting"_s,
            "ossm_restart_confirm"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_restarting"_s + on_entry<_> / (drawPage(ossmRestartingPage), startOssmRestartWait),
            "ossm_restarting"_s + event<disconnected_event> / disconnectQuiet,
            "ossm_restarting"_s + event<done> / disconnectQuiet = "device_search"_s,
            "ossm_restarting"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "ossm_restarting"_s + boost::sml::on_exit<_> / cancelOssmRestartWait,

            // OSSM Pairing: the OSSM registers itself with the dashboard on
            // go:pairing; we follow its state characteristic (ossm_state_event).
            "ossm_pairing"_s + on_entry<_> / (drawPage(ossmPairingConnectingPage), resetOssmObserved, startOssmPairing),
            "ossm_pairing"_s + event<ossm_state_event>[ossmPairingDone<>] = "ossm_pairing_success"_s,
            "ossm_pairing"_s + event<ossm_state_event>[ossmPairingFailed<>] / drawOssmPairingFailed = "ossm_pairing_failed"_s,
            "ossm_pairing"_s + event<ossm_state_event>[ossmPairingCodeReady<>] / drawOssmPairingCode = "ossm_pairing_code"_s,
            "ossm_pairing"_s + event<ossm_no_wifi_event>[canShareDeviceWifi] = "ossm_pairing_wifi"_s,
            "ossm_pairing"_s + event<ossm_no_wifi_event> = "ossm_wifi_on_ossm"_s,
            "ossm_pairing"_s + event<ossm_unsupported_event> = "ossm_unsupported"_s,
            "ossm_pairing"_s + event<task_failed_event> / drawOssmPairingOutOfMemory = "ossm_pairing_failed"_s,
            "ossm_pairing"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_code"_s + event<ossm_state_event>[ossmPairingDone<>] = "ossm_pairing_success"_s,
            "ossm_pairing_code"_s + event<ossm_state_event>[ossmPairingFailed<>] / drawOssmPairingFailed = "ossm_pairing_failed"_s,
            "ossm_pairing_code"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_code"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_success"_s + on_entry<_> / drawPage(ossmPairingSuccessPage),
            "ossm_pairing_success"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_success"_s + event<right_button_pressed> = "main_menu"_s,
            "ossm_pairing_success"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_failed"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_failed"_s + event<right_button_pressed> = "main_menu"_s,
            "ossm_pairing_failed"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_pairing_wifi"_s + on_entry<_> / drawPage(ossmPairingWifiPage),
            "ossm_pairing_wifi"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_pairing_wifi"_s + event<right_button_pressed>[pressedByHand && canShareDeviceWifi] / shareOssmWifi = "main_menu"_s,
            "ossm_pairing_wifi"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // The OSSM needs Wi-Fi but is not paired with the remote by code
            // (older, open firmware): it never gets the remote's password.
            "ossm_wifi_on_ossm"_s + on_entry<_> / drawPage(ossmWifiOnOssmPage),
            "ossm_wifi_on_ossm"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_wifi_on_ossm"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM firmware predates go:pairing / go:update
            "ossm_unsupported"_s + on_entry<_> / drawPage(ossmUnsupportedPage),
            "ossm_unsupported"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_unsupported"_s + event<right_button_pressed> = "main_menu"_s,
            "ossm_unsupported"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            // OSSM Update: the OSSM checks and installs on go:update; we follow
            // update.checking -> update.installing (reboot) | update.idle | update.failed.
            "ossm_update_check"_s + on_entry<_> / (drawPage(ossmUpdateCheckPage), resetOssmObserved, startOssmUpdate),
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.idle")] = "ossm_update_none"_s,
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.available")] / drawOssmUpdateAvailable = "ossm_update_available"_s,
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.installing")] = "ossm_update_updating"_s,
            "ossm_update_check"_s + event<ossm_state_event>[ossmInState<>("update.failed")] / drawOssmUpdateFailed = "ossm_update_failed"_s,
            "ossm_update_check"_s + event<ossm_no_wifi_event>[canShareDeviceWifi] = "ossm_update_wifi"_s,
            "ossm_update_check"_s + event<ossm_no_wifi_event> = "ossm_wifi_on_ossm"_s,
#ifdef FLEET_SERVER
            // The machine did not take part (too old, or on its error screen):
            // ask the dashboard to update it instead.
            "ossm_update_check"_s + event<ossm_unsupported_event> = "ossm_dashboard_update"_s,
#else
            "ossm_update_check"_s + event<ossm_unsupported_event> = "ossm_unsupported"_s,
#endif
            "ossm_update_check"_s + event<task_failed_event> / drawOssmUpdateOutOfMemory = "ossm_update_failed"_s,
            "ossm_update_check"_s + event<left_button_pressed> = "main_menu"_s,
            // The OSSM restarts to update, which drops the link while it checks:
            // keep the "do not restart" screen and wait for it to come back.
            "ossm_update_check"_s + event<disconnected_event> / (disconnectQuiet, startOssmRebootWait) = "ossm_update_updating"_s,

#ifdef FLEET_SERVER
            "ossm_dashboard_update"_s + on_entry<_> / (drawPage(ossmDashboardUpdatePage), fleetAskMachineUpdate),
            "ossm_dashboard_update"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_dashboard_update"_s + event<disconnected_event> / disconnect = "main_menu"_s,

#endif
            // The OSSM waits in update.available until we confirm (second go:update)
            // or cancel (back to the main menu sends go:menu).
            "ossm_update_available"_s + event<right_button_pressed> / sendOssmInstall = "ossm_update_updating"_s,
            "ossm_update_available"_s + event<ossm_state_event>[ossmInState<>("update.failed")] / drawOssmUpdateFailed = "ossm_update_failed"_s,
            "ossm_update_available"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_available"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_update_updating"_s + on_entry<_> / (drawPage(ossmUpdateUpdatingPage), startOssmUpdateWait, []() { setLed(LEDColors::updating, 255, 700); }),
            "ossm_update_updating"_s + event<ossm_state_event>[ossmInState<>("update.failed")] / drawOssmUpdateFailed = "ossm_update_failed"_s,
            "ossm_update_updating"_s + event<ossm_state_event>[ossmInState<>("update.idle")] = "main_menu"_s,
            "ossm_update_updating"_s + event<ossm_state_event>[ossmLeftUpdate<>] = "main_menu"_s,
            "ossm_update_updating"_s + event<disconnected_event> / (disconnectQuiet, startOssmRebootWait),
            "ossm_update_updating"_s + event<done> / disconnectQuiet = "ossm_reconnect"_s,

            // The OSSM restarts to update: look for it again and reconnect
            // by itself. Cancel gives up and goes to the menu.
            "ossm_reconnect"_s + on_entry<_> / (drawPage(ossmReconnectPage), startReconnect),
            "ossm_reconnect"_s + event<connected_event> = "device_draw_control"_s,
            "ossm_reconnect"_s + event<connected_error_event> / disconnectQuiet,
            "ossm_reconnect"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "ossm_reconnect"_s + event<done> = "device_search"_s,
            "ossm_reconnect"_s + boost::sml::on_exit<_> / stopReconnect,
            "ossm_update_updating"_s + event<left_button_pressed> / disconnect = "main_menu"_s,
            "ossm_update_updating"_s + boost::sml::on_exit<_> / cancelOssmUpdateWait,

            "ossm_update_none"_s + on_entry<_> / drawPage(ossmUpdateNonePage),
            "ossm_update_none"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_none"_s + event<right_button_pressed> = "main_menu"_s,
            "ossm_update_none"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_update_failed"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_failed"_s + event<right_button_pressed> = "main_menu"_s,
            "ossm_update_failed"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "ossm_update_wifi"_s + on_entry<_> / drawPage(ossmUpdateWifiPage),
            "ossm_update_wifi"_s + event<left_button_pressed> = "main_menu"_s,
            "ossm_update_wifi"_s + event<right_button_pressed>[pressedByHand && canShareDeviceWifi] / shareOssmWifi = "main_menu"_s,
            "ossm_update_wifi"_s + event<disconnected_event> / disconnect = "main_menu"_s,

            "restart"_s + on_entry<_> / espRestart,
            "restart"_s = X,

            "deep_sleep"_s + on_entry<_> / enterDeepSleep);

        // clang-format on
    }
};

#endif
