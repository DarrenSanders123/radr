---
title: "Bluetooth Communication"
description: "BLE protocol details and device communication for RADR"
sidebarTitle: "BLE Protocol"
---

This document covers the Bluetooth Low Energy (BLE) communication protocols used by RADR to communicate with supported devices.

## BLE Overview

RADR uses Bluetooth Low Energy (BLE) for all device communication. As a BLE central device, RADR scans for and connects to peripheral devices like the OSSM and Lovense toys.

| Parameter | Value |
|-----------|-------|
| BLE Role | Central |
| Device Name | OSSM-REMOTE |
| Transmit Power | 9 dBm |
| Stack | NimBLE |

## Scan Parameters

| Parameter | Value |
|-----------|-------|
| Scan Interval | 100ms |
| Scan Window | 100ms |
| Scan Type | Active |
| Scan Duration | 5000ms (5 seconds) |

During active scanning, RADR sends scan request packets to devices to retrieve their full advertising data, including device names.

## Connection Parameters

RADR uses optimized connection parameters for responsive control:

| Parameter | Value | Description |
|-----------|-------|-------------|
| Min Interval | 12 | 15ms minimum connection interval |
| Max Interval | 12 | 15ms maximum connection interval |
| Latency | 0 | No slave latency (immediate responses) |
| Supervision Timeout | 150 | 1500ms timeout for lost connections |
| Connect Timeout | 5000ms | Maximum time to establish connection |

The 15ms connection interval provides responsive control with minimal latency between encoder turns and device response.

## Device Discovery

RADR identifies supported devices by their advertised service UUIDs:

### Research And Desire Devices

| Device | Service UUID |
|--------|--------------|
| OSSM | `522B443A-4F53-534D-0001-420BADBABE69` |
| LKBX | Pending implementation |
| DTT | Pending implementation |

### Lovense Devices

| Device | Service UUID |
|--------|--------------|
| Domi 2 | `57300001-0023-4BD4-BBD5-A6920E4C5653` |
| Other | Via Buttplug.io registry |

### Buttplug.io Devices

Devices supported via the Buttplug.io protocol are identified using UUIDs from the dynamic registry (`registry.json`). This registry can be updated via firmware updates without code changes.

## OSSM Protocol

RADR communicates with OSSM using a custom BLE protocol:

### Service Structure

```
Service: 522B443A-4F53-534D-0001-420BADBABE69
├── Position Characteristic
├── Speed Characteristic
├── Depth Characteristic
├── Sensation Characteristic
├── Stroke Characteristic
└── Pattern Characteristic
```

### Command Format

Commands are sent as byte arrays to the appropriate characteristic:

| Parameter | Data Type | Range |
|-----------|-----------|-------|
| Speed | uint8_t | 0-100 |
| Depth | uint8_t | 0-100 |
| Sensation | uint8_t | 0-100 |
| Stroke | uint8_t | 0-100 |
| Pattern | uint8_t | Pattern index |

### Pattern Selection

Patterns are selected by index:

| Index | Pattern Name |
|-------|--------------|
| 0 | Simple Stroke |
| 1 | Teasing Pounding |
| 2 | Robo Stroke |
| 3 | Half'n'Half |
| 4 | Deeper |
| 5 | Stop'n'Go |
| 6 | Insist |

## Lovense Protocol

For Lovense devices with direct integration (Domi), RADR uses the Lovense BLE protocol:

### Vibration Control

```
Command: Vibrate:{level};
Level: 0-16
```

### Battery Query

```
Command: Battery;
Response: {percentage}
```

### Power Control

```
Command: PowerOff;
```

## Buttplug.io Devices

For devices supported via Buttplug.io, RADR implements a subset of the Buttplug protocol:

- **Vibrate** — Set vibration level (0-1 float, mapped to device range)
- **Linear** — For thrusting devices
- **Rotate** — For rotating devices

Not all devices support all commands. RADR queries device capabilities during connection.

## Connection Recovery

If RADR loses connection to a device:

1. **Detection** — Connection loss detected within supervision timeout (1500ms)
2. **Reconnection** — Automatic reconnection attempt within 2-5 seconds
3. **Safety** — For OSSM, gradual ramp-down during disconnection
4. **Failure** — After failed reconnection, return to main menu

## Security

RADR's own connections to toys and to the OSSM use each device's standard Bluetooth link.

### Pairing an app with RADR

Released firmware is open: a phone or computer uses RADR's RAD BLE service without pairing, the protocol information reports `"security": "open"`, and Settings has no **Bluetooth Pairing** or **Forget Bluetooth** entry. The **Allow Bluetooth control?** prompt below still applies.

Firmware built with `-D RADR_BLE_PAIRING=1` requires pairing, and the rest of this section describes such a build. Only a phone or computer paired with RADR can use its RAD BLE service. Pairing happens on RADR itself:

1. On RADR open the RADR tab, **Settings**, **Bluetooth Pairing**. Pairing stays open for two minutes while the page shows; **Back** closes it. After two minutes press **Pair** to open it again.
2. In the app, choose RADR. RADR shows a six-digit code; type it on the phone or computer.
3. RADR shows **Paired**. The phone or computer reconnects later without a code.

- Pairing is possible only while that page is open, and the page opens only from RADR's own button, never over Bluetooth.
- A connection that is not paired can read only RADR's name, its protocol information and the basic device information (maker, model, firmware and hardware version); every request answers `pairing_required`, and RADR ends a connection that has not paired within a minute. The protocol information reports `"security": "paired"`.
- Pairing does not replace the **Allow Bluetooth control?** prompt below: a paired app still asks on RADR before it takes control.
- **Settings**, **Forget Bluetooth** removes every pairing, an OSSM's included. Remove RADR from the Bluetooth settings of the phones and computers too, then pair them again.

### Bluetooth control from an app

RADR also offers the RAD BLE service, so R+D tools can read its state and drive it. Reading needs nothing. Before an app may change anything (press buttons, turn the dials, move between screens, change the connected device's speed, stroke, depth, sensation or pattern, set up or forget Wi-Fi, rename RADR, restart or update RADR), a person allows it on RADR:

- RADR asks **Allow Bluetooth control?** on its screen. Press **Allow** (right button) to approve, or **Deny** (left button). Presses in the prompt's first second are ignored.
- RADR asks only from its main menu, settings or device list, with the screen awake. During a session or a job it does not ask; open the main menu first.
- Deny, or 20 seconds without an answer, refuses. No app can ask again for 30 seconds.
- The approval belongs to the app's control lease. It ends when the app releases the lease, lets it expire or disconnects; the next lease asks again.
- Until then RADR answers every such request with the error code `consent_required` and a message saying what to do.
- While an approved app is in control, the Bluetooth icon in the status bar turns yellow.
- An approved app raises speed, stroke, depth or a dial by at most 10 points per request, and one raise per control goes through every 200 ms; the reply's `value` is what was applied (`limited: true` when it differs from the request). Lowering a value is never held back.

## Debugging

For BLE debugging during development:

1. Use a BLE sniffer (nRF Connect, Wireshark with BLE adapter)
2. Enable serial logging in firmware (`LOG_LEVEL_DEBUG`)
3. Monitor connection events and characteristic writes

## Further Reading

- **[NimBLE Documentation](https://mynewt.apache.org/latest/network/index.html)** — NimBLE stack documentation.

- **[Buttplug.io Protocol](https://buttplug-spec.docs.buttplug.io/)** — Buttplug device protocol specification.
