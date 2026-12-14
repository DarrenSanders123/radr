# OSSM BLE Control Library - Basics

## Service & Device Info

- **Service UUID**: `522b443a-4f53-534d-0001-420badbabe69`
- **Device Name**: "OSSM"
- **Manufacturer**: "Research And Desire"

## Active Characteristics

The remote's source of truth is `ossm_device.hpp`.

### 1. Command Characteristic (Write)

- **UUID**: `522b443a-4f53-534d-1000-420badbabe69`
- **Purpose**: Send control commands

**Commands**:

```
set:speed:<0-100>        # Stroke speed percentage
set:stroke:<0-100>       # Stroke length percentage
set:depth:<0-100>        # Penetration depth percentage
set:sensation:<0-100>    # Sensation intensity percentage
set:pattern:<0-6>        # Stroke pattern (0-6)
set:force:<0-100>        # Force limit percentage, 100 = no limit (OSSM HAT only)
go:simplePenetration     # Switch to simple penetration mode
go:strokeEngine          # Switch to stroke engine mode
go:warmUp                # Switch to Warm Up Mode (OSSM HAT only)
go:menu                  # Return to main menu
```

`set:force` and `go:warmUp` need an OSSM with an OSSM HAT and firmware that
has the force limit. The remote sends them only when the state reports
`"hat": true` (see [Force limit and Warm Up Mode](#force-limit-and-warm-up-mode)).

**Responses**:

- Success: `ok:<original_command>`
- Failure: `fail:<original_command>`

### 2. State Characteristic (Read/Notify)

- **UUID**: `522b443a-4f53-534d-2000-420badbabe69`
- **Purpose**: Monitor device state and settings

**State JSON Format**:

```json
{
  "state": "<state_name>",
  "speed": <0-100>,
  "stroke": <0-100>,
  "sensation": <0-100>,
  "depth": <0-100>,
  "pattern": <0-6>,
  "hat": <true|false>,
  "force": <0-100>
}
```

`hat` (an OSSM HAT is installed) and `force` (the force limit, 100 = no
limit) come from OSSM firmware with the force limit. Older firmware sends
neither: the remote then reads `hat` as `false` and `force` as `100`
(`ossmStateHat`, `ossmStateForce` in `ossm_state_parser.hpp`).

**Key States**:

- `idle` - Initializing
- `menu` - Main menu
- `simplePenetration` - Simple penetration mode
- `strokeEngine` - Stroke engine mode
- `error` - Error state

### 3. Speed Knob Config Characteristic (Write)

- **UUID**: `522b443a-4f53-534d-1010-420badbabe69`
- **Purpose**: Configure speed knob behavior

**Values**:

- `true` - Speed knob acts as upper limit for BLE commands (default)
- `false` - Speed knob and BLE speed are independent

### 4. Pattern List Characteristic (Read)

- **UUID**: `522b443a-4f53-534d-3000-420badbabe69`
- **Purpose**: Get available stroke patterns

**Pattern JSON Format**:

```json
[
  { "name": "Simple Stroke", "idx": 0 },
  { "name": "Teasing Pounding", "idx": 1 },
  { "name": "Robo Stroke", "idx": 2 },
  { "name": "Half'n'Half", "idx": 3 },
  { "name": "Deeper", "idx": 4 },
  { "name": "Stop'n'Go", "idx": 5 },
  { "name": "Insist", "idx": 6 }
]
```

### 5. Pattern Description Characteristic (Write/Read)

- **UUID**: `522b443a-4f53-534d-3010-420badbabe69`
- **Purpose**: Get a pattern's description
- **Usage**: Write a pattern `idx`, then read the description string

### 6. Pairing Characteristic (Read/Write)

- **UUID**: `522b443a-4f53-534d-0010-420badbabe69`
- **Purpose**: Device identity and Wi-Fi credential sharing
- **Read**: `MAC;chipModel;wifiConnected;md5;version;efuseMacHex`
- **Write**: `9;SSID;PASSWORD` shares Wi-Fi credentials with the OSSM. The RADR writes it
  only when the user presses Share Wi-Fi on a WiFi Required page (`shareWiFi`), never on
  connecting, and never logs the value. It writes it only to an OSSM that reports
  `"security":"paired"` in its Protocol Info, over a link encrypted with a key from code
  pairing (`canShareWiFi`, `ossm_link::maySendWifiPassword`, native test
  `test/test_ossm_link_security`). An OSSM on older, open firmware never gets it.

## Pairing with the remote

An OSSM in RAD BLE Paired mode (`"security":"paired"` in the Protocol Info
characteristic `522b443a-4f53-534d-0002-420badbabe69`, readable before pairing)
answers only a remote paired with it by code. `OSSM::secureLink` runs on the
connection task once the service is found, before anything is subscribed:

- An open OSSM, or one without Protocol Info, connects as before.
- With a stored bond, `secureConnection()` encrypts the link; no code is needed.
- Without one, the link is dropped and the Pair with OSSM page asks the user to
  choose Bluetooth Pairing on the OSSM and press Pair. The remote then connects
  again and pairs as a keyboard-only central inside `radble::CentralPairingScope`:
  the OSSM shows six digits and the user types them (`services/linkPairing.h`,
  `pages/linkPairing.h`). Nothing answers for the user: the remote never injects a
  fixed code and refuses numeric comparison.
- A link that is not encrypted with a key from code pairing afterwards (the OSSM's
  pairing was not open, a wrong code, a timeout) leads back to the page. A bond the
  OSSM has forgotten fails with "PIN or key missing"; NimBLE deletes it and the
  next attempt pairs afresh.

## Connection Flow

1. Scan for "OSSM" device
2. Connect and discover service
3. Read the Protocol Info security; pair or re-encrypt a Paired OSSM (see
   "Pairing with the remote")
4. Subscribe to state notifications
5. Read initial state and patterns
6. Request the control mode (`go:strokeEngine`, `go:warmUp` or
   `go:simplePenetration`), unless the OSSM shows an error page: there a
   press opens help and the next one restarts the OSSM
7. Send commands as needed

### Modes and homing

The OSSM ignores mode requests while it homes, and a request that finds it
unhomed starts a home. Either way the home ends in the OSSM menu; the OSSM
never enters a mode on its own afterwards. So every mode request also records
the wanted mode on the RAD BLE client and starts a follower task
(`ossm_mode_follow_logic.h`, native test `test/test_ossm_mode_follow`). It
polls `state.read` while the OSSM homes, asks for the mode again when homing
ends (at most 3 times), and stops on an error page, on a menu, restart,
update or pairing request, on disconnect, or after 150 s. It holds only the
shared RAD BLE client, never the device, and does nothing on OSSM firmware
without RAD BLE replies.

A mode request is a press of the OSSM's button, so the remote reads the
OSSM's state before it sends one, both on connect and when a mode is picked
from the menu (`connectAction`, `pickAction`):

- While the OSSM homes nothing is sent. The follower asks once homing ends.
- On the error page, "update available", a running check or install, and the
  restart page nothing is sent, ever (`neverPress`). Two presses on the error
  page restart the OSSM. The "no update" and "update failed" pages are
  pressed: a press there only goes back to the OSSM menu.
- An OSSM already in the mode is left alone.

The remote sends `go:menu` each time its own menu opens. It skips it while
the OSSM is known to be homing (`menuCommandNeeded`), because on OSSM firmware
up to 1.0.77 that cancels the home. If the last state read said "homing" but
is more than 2 s old, the state is read again first (`menuStateReadNeeded`).

### Force limit and Warm Up Mode

An OSSM with an OSSM HAT can limit its stroke force. The limit is a
percentage; 100 means no limit. The remote offers it only when the state read
on connect has `"hat": true`. Without that, every screen is as it was.

- **Warm Up Mode** is Stroke Engine with the force limit starting at 30. It
  is the OSSM menu entry after Stroke Engine and sends `go:warmUp`. The OSSM
  runs it in its Stroke Engine states (`strokeEngine`, `strokeEngine.idle`,
  ...), so the follower asks again with `go:warmUp` and treats a
  `strokeEngine` state as reached (`ossm_mode_follow::inMode`). The remote
  shows the Stroke Engine controls.
- **Force Limit** is one more setting on the right dial, between Depth and
  Sens. (the dial orders its settings by name), with a Force tab. It is
  changed like the others and sent as `set:force:<0-100>`; the dial shows 100
  as "Off". Simple Penetration gains Force and Stroke tabs. Streaming shows
  a Force Limit dial instead of the text page.
- **The force gauge** is a bar that fills with the OSSM's live force reading,
  with a tick at the force limit (`components/ForceGauge.h`). Both are 0 to
  100 on one scale, so the OSSM backs off where the fill reaches the tick;
  there is no tick while the limit is off. It sits between the two dials on
  the Stroke Engine, Warm Up Mode and Simple Penetration screens and under
  the dial on the streaming screen. The reading is `forceLoad` in the OSSM's
  RAD BLE status notification (characteristic `...2010...`), which the remote
  subscribes to on connect, only for an OSSM with an OSSM HAT, and reads once
  so the gauge is there before the OSSM moves. That characteristic is looked
  up after every other one, not through `characteristics` (see
  `subscribeForceGauge` for why the order matters). The notification arrives when
  the OSSM's status changes, four times a second at most; the callback reads
  the one number without building a JSON document
  (`force_gauge::readInt`). OSSM firmware from before the gauge sends no
  reading, and the gauge stays hidden. The tick follows the remote's own copy
  of the limit, so it moves with the dial.
- The OSSM resets the limit each time it enters a mode: to 100 in Stroke
  Engine, Simple Penetration and streaming, to 30 in Warm Up Mode. The remote
  resets its copy with the other settings (see "Settings on entering a mode").

### Settings on entering a mode

The OSSM sets its settings each time it enters a mode, whatever they were
before:

| Mode | Speed | Stroke | Depth | Sensation | Force limit |
| --- | --- | --- | --- | --- | --- |
| Stroke Engine | 0 | 50 | 10 | 50 | 100 (off) |
| Warm Up Mode | 0 | 50 | 10 | 50 | 30 |
| Simple Penetration | 0 | 0 | 50 | 50 | 100 (off) |
| Streaming | 0 | 50 | 50 | 50 | 100 (off) |

The remote reads the state once, on connect, and sends a dial only when it
changes. So it sets its copy to the same values whenever it asks for a mode
(`ossm_command::settingsOnEntry`, which mirrors the OSSM's reset functions in
`software/firmware/src/ossm/state/actions.cpp`; keep the two in step). Nothing
is sent for this, and the control screen is drawn afterwards from the copy.
The pattern is not reset.

On connect the remote keeps the settings it just read when the OSSM is
already in a play mode, and takes the entry settings when the OSSM has yet to
enter one (`ossm_mode_follow::connectSettings`). If the state cannot be read,
it takes them too but leaves Speed alone: a Speed shown as 0 is not sent
again, so Pause would not stop an OSSM that is moving.

When a mode is picked and the OSSM is already in it, the remote reads the
settings again instead of taking the entry settings: the OSSM did not reset
them, and the remote's copy can be old.

Simple Penetration has no depth on the remote. Its stroke bar is drawn with
depth 100.

### When a dial value is sent

The remote keeps the settings as floats and the OSSM's state can report a
fraction, while the dials and `set:` use whole percents. A setter compares
the dial value with the rounded setting (`ossm_command::wholePercent`) and
sends `set:` once for each new whole percent. The same value goes out again
only when the dial is turned against its end stop, so turning Speed down at 0
repeats the stop (`ossm_command::shouldWriteSetting`, native test
`test/test_ossm_command_encoding`). The quarter steps between two detents do
not send anything (radr#134).

## RAD BLE Requests (Machine Settings)

The remote's OSSM settings pages use RAD BLE v1 JSON on top of the command
characteristic. Client: `ossm_rad_ble.{h,cpp}`; request building, reply
parsing and geometry validation: `lib/OssmSettingsLogic/src/ossm_rad_ble_logic.h`
(native test `test/test_ossm_rad_ble_logic`).

- **Request**: write JSON to the command characteristic
  (`522b443a-4f53-534d-1000-420badbabe69`).
- **Response characteristic** (Indicate): `522b443a-4f53-534d-1100-420badbabe69`.
  Each reply carries the request `id` and a `stage`. Skip `accepted` and wait
  for `completed` or `failed` (2 s timeout).

```json
{"v":1,"id":1,"op":"setting.read","path":"setting.machine.maxStrokeMm"}
{"v":1,"id":1,"stage":"completed","ok":true,"code":"ok","result":{"value":300,"active":500,"restartRequired":true}}
```

`value` is stored in NVS, `active` is in use since boot. Writes need a
control lease, which the remote releases straight away:

```json
{"v":1,"id":2,"op":"control.acquire","args":{"ttl":5}}
{"v":1,"id":3,"op":"setting.write","path":"setting.machine.maxStrokeMm","args":{"value":300},"lease":<token>}
{"v":1,"id":4,"op":"control.release","lease":<token>}
```

### Machine geometry paths

These apply only after the OSSM restarts.

| Path | Units | Rule |
|------|-------|------|
| `setting.machine.stepsPerRev` | steps | > 0, whole number |
| `setting.machine.pulleyToothCount` | teeth | > 0, whole number |
| `setting.machine.beltPitchMm` | mm | > 0 |
| `setting.machine.maxRpm` | rpm | > 0 |
| `setting.machine.maxStrokeMm` | mm | > 50 |

The whole set must also give at least 2 steps/mm and at most 100000 steps/s.
The OSSM checks each write against its stored values with only that field
changed, so the remote orders multi-field writes so every step is valid.
An OSSM without the response characteristic, or one that replies
`unknown_path` or times out, shows "Update OSSM to change settings".

### Remote UI

On the control screens, Menu is lit when the OSSM is paused or at speed 0 and
opens the settings list (its first row opens the main menu). Pressing it
while it is grey shows "Pause First" for 1.5 s. Kept edits stay on the remote
until the confirm screen's Restart writes them and restarts the OSSM; Cancel
drops them and Edit returns to the list.
