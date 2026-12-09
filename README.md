# WS_RailwayWatch

The `esp-idf` branch adds a native **ESP-IDF 6.0.2 C implementation** in [firmware/esp-idf](firmware/esp-idf/README.md), with NimBLE and native GPIO/I2C/NVS APIs. Use that directory’s build instructions for the C port. The Arduino implementation and its instructions below are retained as a visual/behavior reference; the released Arduino firmware remains available. The BLE UUIDs and packet format are compatible.

Firmware for the **Waveshare ESP32-S3-ePaper-1.69-ER2**: a round white dial in the 400 × 400 framebuffer, sixty black minute marks, twelve heavy hour batons, black hands and a red lollipop seconds hand inspired by Swiss railway clocks. The dial is drawn directly into the panel's six-colour framebuffer. The visible screen is circular: all drawing is clipped to a radius of 198 pixels around its centre, leaving a two-pixel inset. Hour markers, hands, notifications and pairing text stay within that circle. No image files or SD card are needed. The reference-guided face uses broad black hands, long hour batons, short minute ticks, a larger red seconds disc, and separated MONDAINE / railway lettering in an original embedded sans-serif bitmap alphabet. Two separate outlined windows beside the 3 o’clock marker show the local weekday (MON–SUN) and two-digit day of month. Hands pass over the windows as on an analogue watch; unset time shows dashes.

![Firmware-rendered dial](docs/watch-face.png)

## Hardware limitation

This board's E Ink Spectra 6 display has a specified **17-second full refresh**. It cannot animate a second hand or reproduce a Mondaine stop2go movement. This firmware captures the time when starting a frame, then refreshes automatically every five minutes or on a KEY button press. A press during a refresh queues one follow-up refresh using the latest time; repeated presses coalesce. The red hand shows the captured second; it does not tick. The image is already about one refresh duration old when it settles, and remains unchanged until the next refresh. A watch that needs live seconds requires a faster display.

The RTC and ESP32 keep time independently of the visible image. BLE commands remain responsive during refreshes. The firmware neither uses unsupported partial-refresh waveforms nor claims accurate live seconds. The automatic interval is an application default, not a panel-lifetime guarantee. Confirm acceptable refresh duty and battery life with Waveshare before prolonged continuous use.

## Implemented

- Day/date windows use the same local-time snapshot as the hands, including local midnight, month/year changes and leap days. They update on the next button, periodic or state-change refresh.
- Onboard PCF85063 retains UTC time while its battery supply remains present. Boot checks oscillator-stop and calendar validity; an invalid clock displays SET TIME VIA BLE rather than invented time.
- BLE hooks set UTC and local offset, show/hide the red hand, and inject/dismiss a notification. Offset and display preference persist in NVS. The phone supplies timezone/DST changes.
- A notification card displays up to 120 printable ASCII characters. Short-press KEY to refresh the time and dismiss any displayed notification; hold it for two seconds to open pairing for two minutes and request a passkey-screen refresh.
- Passkey pairing, bonding and encrypted authenticated characteristics. New phones require the physical pairing window. The passkey is displayed during that window and logged over USB for development.
- Separate FreeRTOS display worker, bounded command queue and coalesced refreshes. Panel BUSY timeout cuts display power instead of hanging indefinitely; status exposes panel failure. Shared I2C accesses use a mutex.
- Official dual-controller display/power driver, with timeout, scheduler-yield and bus-lock additions. The panel sleeps and ALDO2 switches off after each frame.

The ESP32 stays awake and advertises BLE; this is functional development firmware, not a battery-optimized daily-wear build. No battery runtime is claimed. IMU, microphones, speaker, SD, deep sleep, OTA, full mobile apps and Apple ANCS are outside this implementation. The included GATT contract and Swift/Kotlin packet helpers provide the companion-app starting points.

## Build and flash

Use Arduino-ESP32 **3.2.0**, the version documented for this board. No third-party Arduino libraries are required; Bluetooth, Preferences and Wire ship with the core.

```sh
arduino-cli core install esp32:esp32@3.2.0 \
  --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
cd WS_RailwayWatch
./tools/build.sh
arduino-cli board list
./tools/flash.sh /dev/cu.usbmodemYOUR_PORT
```

The scripts select ESP32S3 Dev Module, 32 MB flash, OPI PSRAM, USB CDC, and the core's 32 MB flash / 4.8 MB app partition scheme. In Arduino IDE, open `firmware/RailwayWatch/RailwayWatch.ino` and select those same options. Flashing replaces the existing application; back up anything needed from the factory installation first. If download mode is needed, hold BOOT while powering on. Serial output is 115200 baud.

Local compiled outputs are in `build/`; `RailwayWatch.ino.merged.bin` includes the bootloader and partition table. Prefer `flash.sh`, which uploads the correct binary sections using the Arduino core. Do not flash only the application binary at address zero.

After boot, hold KEY for two seconds, wait for the passkey to appear, connect the companion/reference client and set time. The default face has the red hand enabled. Time, preference and notification changes request a refresh, coalesced with a 60-second cooldown between automatic state-change refreshes. KEY presses bypass that cooldown but wait for an active refresh to finish. Each refresh still takes roughly 17 seconds. The first startup frame is an unset-clock screen unless retained RTC time is valid.

To change the occasional interval, edit `AutomaticRefreshMs` in `firmware/RailwayWatch/WatchConfig.h` (default five minutes). Set it to zero to disable periodic refreshes; boot, KEY presses, pairing-screen changes and BLE state changes can still refresh the display.

See [BLE-PROTOCOL.md](docs/BLE-PROTOCOL.md) for UUIDs, binary packets, application ACKs, platform integration and the iOS system-notification boundary. A Python desktop reference client and Swift/Kotlin packet builders are included.

## Verification

```sh
./tools/check.sh
python3 -m unittest discover -s tests -p 'test_*.py'
./tools/build.sh
```

Host C++ tests run with AddressSanitizer and UndefinedBehaviorSanitizer. They cover periodic/button refresh scheduling, busy-state coalescing, timer wraparound, packet validation, fragmented notification assembly, overflow rejection, framebuffer boundaries, circular clipping for dial/notification/pairing/unset-time screens, baton/hand coordinates, day/date placement, local calendar rollover (including leap day and year boundaries), and palette. The face preview is rendered by the same drawing code compiled into firmware. Python packet-builder tests are in `tests/test_companion.py`. The Swift packet helper also passed `swiftc -typecheck`; the Kotlin helper has not been compiled in this environment.

This project has been cross-compiled for ESP32-S3 with Arduino-ESP32 3.2.0. It has **not been flashed or tested on physical hardware**. Before relying on it, verify these on the actual board:

1. Full-screen orientation, both controller halves and red/black/white mapping; refresh completes without repeated timeout.
2. Physical pairing window, passkey entry, reconnect with stored bond, and rejection of unpaired writes.
3. Phone time/offset changes, RTC battery retention across reset/power removal, oscillator-stop handling and calendar rollover.
4. Multi-fragment notifications, local/remote dismissal, disconnection during transfer and recovery from a panel BUSY fault.
5. Current draw, enclosure/thermal behavior and acceptable display lifetime under the intended refresh schedule.

## Sources and attribution

- [Waveshare board documentation and hardware pinout](https://docs.waveshare.com/ESP32-S3-ePaper-1.69-ER2)
- [Official Arduino setup](https://docs.waveshare.com/ESP32-S3-ePaper-1.69-ER2/Arduino)
- [Official examples](https://github.com/waveshareteam/ESP32-S3-ePaper-1.69-ER2), pinned reference commit `d4b22e44d9eabe4c4291299a399ba8fdb9410d6b`

See [THIRD_PARTY.md](THIRD_PARTY.md) for the copied driver/font files and modifications. The reference-guided dial includes MONDAINE and SBB CFF FFS lettering for this watch-face recreation. This is an independent firmware project, unaffiliated with Mondaine or SBB. The supplied product photograph is used only as a local visual reference and is not distributed in this repository.
