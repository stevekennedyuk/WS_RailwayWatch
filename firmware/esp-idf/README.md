# Native ESP-IDF C firmware

This directory builds the round railway watch directly against **ESP-IDF 6.0.2**, with no Arduino component or application C++ sources. It retains the reference-guided face, local day/date, KEY refresh/pairing controls, RTC, notifications and version-1 companion protocol. The Arduino implementation remains in `../RailwayWatch` for comparison and in the existing releases.

## Build

Install ESP-IDF 6.0.2 and its ESP32-S3 tools using Espressif's installer or `install.sh esp32s3`, then activate its environment (`. "$IDF_PATH/export.sh"`). Use the same SDK version for reproducible configuration.

```sh
cd firmware/esp-idf
idf.py set-target esp32s3
idf.py build
idf.py -p /dev/cu.usbmodemYOUR_PORT flash
idf.py -p /dev/cu.usbmodemYOUR_PORT monitor
```

`tools/build.sh` and `tools/flash.sh PORT` wrap the build and flash steps.

The native development-release ZIP also contains prebuilt binaries under `firmware/esp-idf/build`. To flash those exact binaries without rebuilding, install esptool in a Python environment, enter that build directory, then run:

```sh
python -m esptool --chip esp32s3 -p /dev/cu.usbmodemYOUR_PORT write-flash @flash_args
```

Use all three sections listed in `flash_args` (bootloader, partition table and app); the application alone must not be flashed at address zero. `sdkconfig.defaults` selects the board's 32 MB flash, OPI PSRAM and USB CDC console. `partitions.csv` defines a 4 MB factory app plus NVS/PHY storage; the remaining flash is unused. The default SDK linker can link system C++ runtime components; all application modules and the drawing/protocol component are compiled as C.

This port has its own partition table and NimBLE bonding store. For the first migration from Arduino, back up anything needed, then use `idf.py -p PORT erase-flash` before flashing if a clean migration is desired. Erasure removes preferences and bonds. Forget the previous phone pairing and pair again using KEY and the displayed passkey. Do not assume Arduino Bluetooth bonds migrate to NimBLE. Normal boot never automatically erases NVS on errors.

Use `idf.py menuconfig` → **Railway watch** to change the five-minute periodic interval (zero disables periodic refresh) and the automatic state-change cooldown. A short KEY press refreshes/dismisses; holding KEY for two seconds opens pairing for 120 seconds. Manual requests wait for any active refresh, then bypass the automatic cooldown. The panel still takes approximately 17 seconds per full refresh.

## Modules

| Source | Responsibility |
|---|---|
| `components/watch_core/watch_draw.c` | Circular dial, reference proportions, calendar windows, notification/pairing overlays |
| `components/watch_core/watch_core.c` | Binary protocol validation, message assembly, calendar/RTC conversion and refresh policy |
| `main/watch_board.c` | Native GPIO, I2C, PMIC and RTC; half-duplex display transport |
| `main/EPD_1in69e.c` | Vendor-derived dual-controller initialization, OTP reads and refresh sequence |
| `main/watch_ble.c` | NimBLE GATT, Secure Connections/passkey pairing, bond persistence and status |
| `main/watch_app.c` | NVS settings, command processing, FreeRTOS queues and task ownership |

The board uses a single shared I2C bus, with a mutex around compound transactions. The vendor bit-banged display transport is retained because initialization reads OTP data over the same bidirectional data pin and addresses two controllers; replacing that transport is not needed for feature parity. Its clock has explicit 1 μs high/low delays. The display worker owns its framebuffer and GPIO operations. Protocol commands are copied into a bounded queue and applied by the app task. BLE status bytes are protected by a critical section; cross-task flags use C atomics.

The service and characteristic UUIDs and packet lengths remain unchanged; see `../../docs/BLE-PROTOCOL.md`. NimBLE requires authenticated encryption with 16-byte keys. New peers need the physical pairing window; repeat pairing can replace a stored bond only during that window. Up to four bonds persist. Secure Connections is required, and legacy pairing is disabled. The passkey is random per boot and appears on the pairing screen (and serial console for development).

Native firmware additionally reports result **5** if saving a setting to NVS fails. A set-time command can have already updated the RTC/system clock before an offset save fails; retry settings explicitly after resolving storage failure. Attribute access checks link security, and status updates are scheduled through NimBLE. Live pairing, privacy-address reconnection and subscription behavior still require phone tests.

## Verification

```sh
./tools/check-host.sh
idf.py build
```

The host script compiles the actual C component with C17, warnings as errors, AddressSanitizer and UndefinedBehaviorSanitizer. It checks packets, fragmented messages, refresh scheduling, local calendar rollover, RTC BCD/calendar validity, framebuffer guards and circular overlays. When the retained Arduino source is present, it also compares eight entire C/C++ framebuffers and 10,000 packet-validation cases. `build-host/watch-face.ppm` is rendered by the C component.

Cross-compilation proves the sources link against the selected SDK. It does not prove the board's display or Bluetooth behavior. Before a normal-use release, verify both display controller halves, RTC/battery retention, passkey entry, bonded reconnection, rejected unpaired writes, CCCD subscriptions, notification delivery, storage errors and repeated button presses on hardware. This port stays awake for BLE and does not introduce battery-life claims, deep sleep, OTA or Apple ANCS.
