# Companion app contract, version 1

The watch is a BLE peripheral named **Railway Watch**. iOS uses CoreBluetooth; Android uses BluetoothGatt. These are custom GATT services, not Bluetooth Classic or a standard smartwatch profile. No internet account is required.

| Attribute | UUID | Properties |
|---|---|---|
| Service | `f9ba1000-8c7d-4f7e-9a31-2ba9d5016900` | Advertised |
| Command | `f9ba1001-8c7d-4f7e-9a31-2ba9d5016900` | Write with response, authenticated encryption |
| Status | `f9ba1002-8c7d-4f7e-9a31-2ba9d5016900` | Read, Notify, authenticated encryption |

## Connection and pairing

1. Hold the board's KEY button for two seconds. This opens a 120-second pairing window. The six-digit passkey appears at the next screen refresh; USB serial prints it immediately. Wait until the code is visible before connecting.
2. Scan by service UUID, connect, discover the service and characteristics. Accessing an encrypted characteristic triggers the phone's OS pairing dialog. Enter the passkey shown by the watch. Secure Connections, passkey authentication and bonding are requested.
3. Enable notifications on Status (CCCD), then read Status for the initial sequence number. Previously bonded devices may reconnect without opening the window. Unbonded connections outside the window are disconnected.
4. Send one command at a time with response. An ATT success means the command was queued, not applied. Wait for Status with a changed sequence number and matching opcode, result zero, before sending the next command. Periodic status notifications repeat the current sequence. Read Status if a notification is missed. On a timeout, reconnect and resynchronise; do not blindly resend append fragments.
5. Send UTC plus the phone's current offset on connection and when time, zone, or daylight-saving offset changes. The watch stores a numeric offset, not a timezone rule database.

The passkey is random per boot; the same boot uses the same passkey. Bonds persist in ESP32 NVS. Erasing all flash removes bonds and preferences; remove the watch from the phone's Bluetooth settings too. USB serial exposes the passkey for development. Pairing, reconnection and permission behavior still require real iOS/Android device verification.

## Commands

All integers are little endian; all packets fit the default 20-byte ATT payload. Malformed lengths, unknown opcodes, invalid dates/offsets and invalid ASCII are rejected. Notification IDs must be nonzero. Only the latest committed notification is displayed; it stays until dismissed or replaced. Notifications are held in RAM and disappear on reboot.

| Opcode | Bytes after opcode | Action |
|---|---|---|
| `01` | UTC Unix seconds `uint32`, offset minutes `int16` | Set RTC and system time; persist offset |
| `02` | offset minutes `int16` | Set/persist local UTC offset |
| `03` | `00` or `01` | Hide/show red hand; persist preference |
| `10` | ID `uint32`, 1–15 ASCII bytes | Begin/replace staging notification |
| `11` | same ID `uint32`, 1–15 ASCII bytes | Append to staging notification |
| `12` | same ID `uint32` | Commit staging notification to display state |
| `13` | displayed ID `uint32` | Dismiss that notification |

Supported dates: 2000-01-01 through 2099-12-31 UTC. Offset: −720 through +840 minutes. Notification text: printable ASCII, maximum 120 bytes, four lines of 30 characters, hard-wrapped. Transliterate or replace Unicode before sending; helpers replace unsupported characters with `?`. Begin starts a new staging message; append/commit with the wrong ID fails. Overflow leaves existing staging text unchanged. An application should expire/retry an entire message using a new begin after errors. A short KEY press requests a fresh time snapshot and clears the displayed notification locally; this is reflected in status. If the panel is already refreshing, presses coalesce into one follow-up refresh.

Clock and notification ACKs confirm state changes immediately. State changes request a display refresh with a 60-second automatic cooldown. Idle time-only refreshes happen every five minutes by default. KEY requests bypass the automatic cooldown and wait only for an active panel operation to finish; each operation still takes about 17 seconds. No vibration motor is present or driven, and audio is not enabled by this firmware.

## Status (20 bytes)

| Offset | Type | Meaning |
|---|---|---|
| 0 | u8 | Protocol version = 1 |
| 1 | u8 | Last processed command opcode; 0 for invalid empty/oversize packet or queue overflow |
| 2 | u8 | Result: 0 OK, 1 malformed, 2 command queue overflow, 3 RTC I/O failure, 4 staging/ID mismatch or text overflow; native ESP-IDF adds 5 for settings-storage failure |
| 3 | u8 | Flags: bit 0 clock valid, bit 1 connected, bit 2 pairing window open, bit 3 show red hand |
| 4 | u32 | Processed command sequence, wraps at 32 bits |
| 8 | u32 | Current UTC Unix seconds; zero if not set |
| 12 | i16 | Local offset minutes |
| 14 | u8 | Display: 0 idle, 1 rendering/refreshing, 2 driver/allocation failure |
| 15 | u8 | Automatic state-change cooldown seconds = 60 (KEY bypasses it) |
| 16 | u32 | Current notification ID, zero if none |

Status is sent after commands and approximately every five seconds while connected. Queue capacity is eight commands; use serialized application ACKs to avoid overflow. State and display errors are independent: a successful time ACK does not imply a successful panel refresh. This is a development protocol without OTA or battery telemetry.

## Mobile integration hooks

Packet builders are in `companion/ios/WatchProtocol.swift` and `companion/android/WatchProtocol.kt`. They are source helpers, not complete applications or tested Bluetooth transports.

For iOS, add `NSBluetoothAlwaysUsageDescription`, discover the service using `CBUUID`, subscribe with `setNotifyValue(true, for:)`, and write each packet with `.withResponse`. Parse application ACKs from `didUpdateValueFor`. Use the `bluetooth-central` background mode only if your app needs it; background execution remains subject to iOS scheduling. Call `setTime` on connect and when the app observes a significant time or timezone change.

For Android, request the Bluetooth permissions applicable to the target OS, discover the service and enable status notifications both locally and in the CCCD. Write commands with `WRITE_TYPE_DEFAULT` and wait for application ACKs. A companion app can forward notifications through a user-authorized [NotificationListenerService](https://developer.android.com/reference/android/service/notification/NotificationListenerService). Respect user filters and platform restrictions; do not forward sensitive fields by default. The Kotlin helper uses `java.time` and code-point APIs; target API 24+ with core library desugaring for `java.time`, or API 26+.

An iOS app can send its own messages through this service. Other apps' system notifications require a watch-side [Apple Notification Center Service client](https://developer.apple.com/library/archive/documentation/CoreBluetooth/Reference/AppleNotificationCenterServiceSpecification/Introduction/Introduction.html). **ANCS is not implemented here.** That extension must discover ANCS on the encrypted phone connection, handle Service Changed, subscribe to Notification Source/Data Source, request attributes through its Control Point, parse fragmented UTF-8 responses with length limits, and feed the notification staging path. Custom GATT notification injection alone does not mirror all iPhone notifications.

For desktop smoke testing, use `tools/companion.py` (Python 3.11+, `bleak` in a virtual environment). This uses the same protocol and waits for application ACKs. Pair through the OS prompt; macOS initiates pairing on access to encrypted attributes.

```sh
python3 -m venv .venv
.venv/bin/pip install bleak
.venv/bin/python tools/companion.py --sync --message 'Train to London at 17:42'
.venv/bin/python tools/companion.py --seconds hide
```
