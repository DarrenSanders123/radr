# Screens and Flows

Every screen the RADR firmware can show, how the controls move between them, and
the places where people get stuck. It is the starting point for the remote's UI
redesign: designs should cover each screen here and fix the problems in the last
section.

The map is read from the firmware source. The transition table in
`software/firmware/src/state/machine.h` is the source of truth; when it changes,
update this page. Screen names in `code` are the state names used there.
Screenshots are not included yet: a development build can capture any screen over
USB (see [Display Capture](screen-capture.md)).

## Controls

| Control | Where | What it does |
| --- | --- | --- |
| Left knob | Left side | Speed on the OSSM control screens, vibration on toy screens. Not used in menus. |
| Right knob | Right side | Moves the selection in menus and lists. On the OSSM control screens it changes the setting whose tab is lit. |
| Left button | Under the screen, left | Back, Cancel or Menu, as labelled. |
| Middle button | Under the screen, centre | Pause and Resume, Retry on the device list, Edit on the settings confirmation. Holding it on the Stroke Engine and toy screens stops the device. |
| Right button | Under the screen, right | Select, OK, Patterns, as labelled. |
| Bumpers (`<<` `>>`) | Top edge | Switch between the OSSM and RADR tabs of the main menu, and between the right knob's settings on the OSSM control screens. |

A press on a button that has no label on the current screen often still does
something; the tables below list every button the firmware reacts to, labelled or
not.

The screen dims after 30 seconds without input and turns off after 10 minutes;
the next press or turn brings it back. Bluetooth stays on: only the **Sleep** menu
item puts the RADR to sleep.

## Screens

### Starting and connecting

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Device Search (`device_search`) | "Searching for nearby devices..." for 5 seconds. The RADR starts here after power on, a restart or waking from sleep. | Left (Cancel): main menu. | Device list when the 5-second scan ends. |
| Device list (`device_list`) | Every supported device found, by its Bluetooth name, or "No devices found". | Right knob: choose. Right (Select): connect. Middle (Retry): search again. Left (no label): main menu. | Connecting. |
| Connecting (`device_connecting`) | Connection progress lines ("Initializing connection...", "Connected! Setting up device...", ...). | Left (Cancel): device list. | The control screen for that device; the device list if it fails or the device goes away. |

Connecting to an OSSM asks it for Stroke Engine and opens the Stroke Engine control
screen. An OSSM showing an error page is not asked, so a press cannot restart it.

An OSSM in RAD BLE Paired mode answers only a remote paired with it by code. A remote
that has paired before encrypts the link with its stored bond and connects as usual.
Otherwise these pages come first:

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Pair with OSSM (`ossm_link_pair`) | "This OSSM works only with a remote paired with it. On the OSSM, choose Bluetooth Pairing. Then press Pair and type the code the OSSM shows." After an attempt that did not finish (wrong code, the OSSM's pairing was not open, the link dropped) the page reads "Not Paired". The link is dropped while this page shows, because the OSSM drops a link that has not paired within a minute. | Right (Pair): connect again and pair; only the RADR's own Right button. Left (Cancel): device list. | Connecting for pairing. |
| Connecting for pairing (`ossm_link_connecting`) | "Connecting to the OSSM..." with the connection progress. | Left (Cancel): device list. | Enter Code when the OSSM shows its code. |
| Enter Code (`ossm_link_code`) | Six digit boxes; the current one is lit. | Right knob: the digit. Right (Next, Pair on the last digit): next digit, then send the code; only the RADR's own Right button. Left (Back, Cancel on the first digit): previous digit, or the device list. | Checking the code. |
| Checking the code (`ossm_link_checking`) | "Checking the code..." | Left (Cancel): device list. | The control screen once paired; Not Paired otherwise. |

The RADR keeps the bond, so the next connection needs no code. When the OSSM has
forgotten it, the RADR's bond is deleted and the pages above come back.

### Main menu and RADR settings

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Main menu (`main_menu`) | Two tabs. **OSSM**: Stroke Engine, Warm Up Mode (OSSM HAT only), Simple Penetration, Streaming, Pairing, Update OSSM, Help, Restart OSSM; "No OSSM connected" when none is. **RADR**: Device Search, Settings, Sleep. Opens on the OSSM tab when an OSSM is connected, otherwise on the RADR tab. | Right knob: choose. Right (no label): select. Bumpers: switch tab. Left (no label): back to the control screen of the connected device. | The chosen item. |
| Settings (`settings_menu`) | Go Back, WiFi Settings, Update Device, Restart Device. Builds with `-D RADR_BLE_PAIRING=1` add Bluetooth Pairing and Forget Bluetooth after WiFi Settings. | Right: select. Left: main menu. | The chosen item. |
| WiFi Settings (`wmConfig`) | The setup network "RADR Setup" with its password, new each time the page opens, and a QR code that joins it; "Wi-Fi Connected" once the RADR has joined a network. Opens only from the RADR's own Right button, never over Bluetooth. | Left (Back): settings. | Stays until Back, or returns to Settings when the setup page in the browser has not been used for five minutes or Exit was chosen there. |
| Bluetooth Pairing (`ble_pairing`), pairing builds only | Opens pairing for two minutes: "choose this RADR in the app", then the six-digit code to type, then Paired or "did not finish". Opens only from the RADR's own Right button, never over Bluetooth. | Left (Back, Done): settings, closing pairing. Right (Pair), once pairing has closed: open it again. | Settings. |
| Forget Bluetooth (`ble_forget`, `ble_forget_done`), pairing builds only | Asks before removing every pairing (phones, computers and the OSSM), then the result. | Right (Forget): remove them. Left (Cancel, Done): settings. | Settings. |
| Update Device (`update`, `update.filesystem`, `update.software`) | "Checking for updates...", then the file system and the firmware download. Without Wi-Fi the WiFi Settings page comes first (`update.wifi`) and the check starts once connected. | None (the pages show a Cancel label, see below). | Up to Date or Update Failed, or a restart into the new firmware. |
| Up to Date, Update Failed (`update.uptodate`, `update.failed`) | Result, with the reason on failure. | Left or Right (Restart): restart now. | Restarts after 10 seconds on its own. Bluetooth is off by then, so every update ends in a restart. |
| Restart Device (`restart`) | Shutdown sound. | None. | Device Search after the restart. |
| Sleep (`deep_sleep`) | Screen, LEDs and Bluetooth off. Any of the three buttons under the screen wakes it. | None. | Restarts on waking, then Device Search. |

### OSSM control

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Stroke Engine and Warm Up Mode (`device_draw_control`) | Speed dial (left), a dial for the lit setting (right), tabs Depth, Force (OSSM HAT only), Sensation and Stroke, the stroke bar, the pattern name. With an OSSM HAT, a force gauge between the dials: a bar that fills with the OSSM's live force, with a tick at the force limit. Warm Up Mode is Stroke Engine with the force limit starting low. | Left knob: speed. Right knob: the lit setting. Bumpers: next or previous setting. Middle (Pause/Resume): pause or resume. Hold middle: stop. Right (Patterns): pattern list. Left (Menu): machine settings, only while paused or at speed 0; otherwise the button flashes "Pause First". | Patterns, Device Stopped, OSSM machine settings. |
| Patterns (`device_menu`) | The OSSM's patterns with their descriptions, read from the OSSM on connect. | Right: choose the pattern. Left: back. Left knob keeps controlling speed. | Stroke Engine. |
| Device Stopped (`device_stop`) | "Your device has been stopped and reset to default play settings; but it's still connected." | Left (Back) or Middle: back to the control screen. Right (Home): disconnects and opens the main menu. | Control screen or main menu. |
| Simple Penetration (`simple_penetration_control`) | Speed dial, Stroke dial (plus Force and the force gauge with an OSSM HAT), the stroke bar. | Left knob: speed. Right knob: stroke. Middle (Pause/Resume). Left (Menu): machine settings while paused or at speed 0. No pattern list and no hold-to-stop. | OSSM machine settings. |
| Streaming (`streaming_screen`) | With an OSSM HAT: a Force Limit dial and the force gauge under it. Without: "Streaming Active", the OSSM takes positions from another app. | Right knob: force limit (OSSM HAT). Left (Menu): main menu at any time. | Main menu. |
| OSSM machine settings (`ossm_settings`) | Main Menu, then Steps/rev, Pulley teeth, Belt pitch, Max RPM and Max stroke read from the OSSM ("Loading...", "Could not read settings" or "Update OSSM to change settings" while they cannot be shown). Left knob keeps controlling speed. | Right on Main Menu: main menu. Right on a value: edit it. Left: back to the control screen. | Main menu, edit, confirmation. |
| Edit a value (`ossm_setting_edit`) | One value on the right knob, with what it was. | Right (Keep), Left (Cancel). | Machine settings, or the confirmation when changes are waiting. |
| Restart OSSM? (`ossm_settings_confirm`) | The changes waiting to be saved; they apply only after the OSSM restarts. | Right (Restart): save and restart the OSSM, at speed 0. Middle (Edit): back to the list. Left (Cancel): drop the changes. | Saving, then Restarting OSSM. |

### OSSM menu items

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Pairing (`ossm_pairing`, `ossm_pairing_code`) | "Connecting to the RAD Dashboard...", then a pairing code and a QR code for the dashboard. The OSSM does the network work; the RADR follows its state over Bluetooth. | Left (Back): main menu. | Paired, Pairing Failed, WiFi Required, or Update Your OSSM. |
| Paired (`ossm_pairing_success`) | "Already Paired: This OSSM is already linked to your RAD Dashboard account." | Left or Right: main menu. | Main menu. |
| WiFi Required (`ossm_pairing_wifi`, `ossm_update_wifi`) | The OSSM has no Wi-Fi; Share Wi-Fi sends the RADR's Wi-Fi name and password to it. Shown only for an OSSM paired with the RADR by code. | Right (Share Wi-Fi): sends the RADR's own Wi-Fi to the OSSM when the RADR has Wi-Fi, then main menu. Only the RADR's own Right button shares; a Bluetooth client's press is refused. Left: main menu. | Main menu; choose the item again. |
| WiFi Required, on the OSSM (`ossm_wifi_on_ossm`) | The OSSM has no Wi-Fi and is not paired with the RADR by code (older OSSM firmware): "On the OSSM, choose Wi-Fi Setup and connect it to your network, then try again." No Share Wi-Fi button. | Left (Back): main menu. | Main menu. |
| Update Your OSSM (`ossm_unsupported`) | The OSSM firmware is too old for pairing or updates from the remote. | Left or Right: main menu. | Main menu. |
| Update OSSM (`ossm_update_check`) | "Checking for updates..." on the OSSM. | Left (Back): main menu. | Up to Date, Update Available, Updating OSSM, Update Failed, WiFi Required. |
| Update Available (`ossm_update_available`) | The new version; installing restarts the OSSM. | Right (Update), Left (Cancel). | Updating OSSM or main menu. |
| Updating OSSM (`ossm_update_updating`) | "Your OSSM is downloading and installing an update." Waits up to 3 minutes, or 5 seconds after the OSSM drops the link to reboot. | Left: disconnects and opens the main menu. | Device Search. |
| Help (`ossm_help`) | QR code for docs.researchanddesire.com/ossm. | Left or Right: main menu. | Main menu. |
| Restart OSSM (`ossm_restart_confirm`, `ossm_restarting`) | Confirmation, then "Restarting OSSM" for 8.5 seconds. | Right (Restart), Left (Cancel). While restarting, Left goes to the main menu. | Device Search. |

When the OSSM goes away, its control and menu screens return to the main menu with
the disconnect sound. Restarting OSSM and Updating OSSM expect it to go and search
again instead.

### Toy control

Lovense, Domi and the other toys in the device registry share one screen.

| Screen | Shows | Controls | Leads to |
| --- | --- | --- | --- |
| Toy control (`device_draw_control`) | A Vibrate dial, 0 to 16. | Left knob: vibration. Middle (STOP): vibration to 0. Hold middle: Device Stopped. No other button does anything. | Device Stopped. |

## Main flows

**First use with an OSSM.** Power on, the RADR searches for 5 seconds, the device
list shows the OSSM, Select connects, and the Stroke Engine screen opens. Turning the
left knob starts the OSSM moving.

**Changing mode during play.** Pause (or turn speed to 0), press Menu, which opens the
OSSM machine settings, choose Main Menu, and pick the mode on the OSSM tab. Simple
Penetration and Streaming open their own screens.

**Choosing a pattern.** Press Patterns on the Stroke Engine screen, turn the right
knob, and press Right.

**Stopping.** Press the middle button to pause, or hold it to stop and reset the
settings. From Device Stopped, Back returns to play and Home disconnects.

**Pairing an OSSM with the dashboard.** Main menu, OSSM tab, Pairing. If the OSSM has
no Wi-Fi, Share Wi-Fi sends the RADR's network to it and the user starts Pairing
again. This button is the only way the RADR gives its Wi-Fi to an OSSM: it does not
share on connecting or on joining a network itself, and it shares only with an OSSM
paired with the RADR by code (see Pair with OSSM above). An OSSM on older firmware
sets up its Wi-Fi itself, from its own Wi-Fi Setup menu item. The code and QR code go on the dashboard; the RADR shows Paired when the
dashboard has the OSSM.

**Updating the OSSM.** Main menu, OSSM tab, Update OSSM; the same Wi-Fi step as
pairing. Update confirms the install, the OSSM restarts and the RADR searches again.

**Updating the RADR.** RADR tab, Settings, Update Device. Without Wi-Fi the setup
network opens first. Every outcome ends in a restart.

**Setting up Wi-Fi.** RADR tab, Settings, WiFi Settings: scan the QR code, or join
"RADR Setup" with the password on the screen, and choose the home network in the
page that opens. The page offers only the network form and Exit.

**Pairing an app.** Released firmware needs no pairing. In a build with
`-D RADR_BLE_PAIRING=1`: RADR tab, Settings, Bluetooth Pairing; choose RADR in the
app and type the code the RADR shows. Only paired phones and computers can then use
the RADR over Bluetooth.

**Playing with a toy.** Device Search, choose the toy, turn the left knob. Hold the
middle button and choose Home to leave.

**Leaving.** RADR tab: Sleep turns the remote off until a button press; Settings,
Restart Device restarts it.

## Where people get stuck

From the firmware, the published user guide, the open GitHub issues and the themes
of support requests about the remote.

**Navigation**

1. **A toy screen has no visible way out.** Its Left button does nothing because the
   toy screens never set the paused flag that the main menu check needs
   (`canOpenSettings()` in `devices/device.h`), and no Menu button is drawn. The only
   exit is holding the middle button and choosing Home on Device Stopped.
2. **Menu opens the machine settings, not the main menu.** On the OSSM control
   screens, Menu leads to the geometry settings; changing mode takes Menu, then Main
   Menu. While the OSSM moves, Menu only flashes "Pause First".
3. **The main menu and Settings have no button labels.** Left on the main menu
   returns to play, which nothing on screen says. The device list labels Select and
   Retry but not Left, which goes to the main menu.
4. **The RADR tab is hidden while an OSSM is connected.** The main menu opens on the
   OSSM tab, and Device Search, Settings and Sleep are reachable only with a bumper.
   The bumpers switch tabs here but switch settings on the control screens.
5. **The knobs only move the menu.** On the main menu with an OSSM connected, turning
   the knobs moves the selection and nothing tells the user to pick a mode or press
   Left to go back to play. Support requests describe knobs that "only navigate the
   menu" once the OSSM has homed.

**Labels and copy that do not match what happens**

6. **Update Device shows Cancel, which does nothing.** No button has a transition
   during `update`, `update.filesystem` and `update.software`.
7. **Device Stopped says "still connected", and Home disconnects.**
8. **A new pairing is titled "Already Paired".** The same page is used for a pairing
   that has just finished.
9. **Mixed names:** "WiFi" and "Wi-Fi"; "Update Device" and "Restart Device" for the
   RADR beside "Update OSSM" and "Restart OSSM"; "Your OSSM Remote is now connected to
   WiFi".
10. **The user guide disagrees with the firmware.** It says the RADR starts on the main
    menu (it starts on Device Search) and that the bumpers switch modes.

**Controls that behave differently between modes**

11. **Simple Penetration has no hold-to-stop and no pattern list,** while Stroke
    Engine has both. Its stop state (`simple_penetration_stop`) exists but nothing
    leads to it.
12. **The stroke bar draws stroke as a share of depth** ([#103](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/issues/103)),
    which is not where the OSSM actually moves.
13. **Turning a knob can send the same setting several times** ([#134](https://github.com/researchanddesire/Open-Source-Wireless-Remote_RADR/issues/134)):
    the settings are floats and the knob values whole numbers.

**Connecting, updating and power**

14. **Connecting after flashing, and toys that do not connect.** Support requests
    about the remote most often concern the first connection to an OSSM after using
    the web flasher, and Lovense toys that do not appear or connect. Every Lovense
    toy is still marked experimental.
15. **Updates.** Requests describe updates that seem to hang or end on a red screen,
    and web flasher errors. On the RADR, a failed update shows its reason and
    restarts after 10 seconds.
16. **Battery.** Remotes that run only while plugged in are the other common request.
    That is a hardware fault, not a screen problem.
17. **Waiting screens without a way back.** Restarting OSSM has no labelled button
    (Left works), and the update pages have none that works.
