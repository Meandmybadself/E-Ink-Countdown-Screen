# Countdown Timer - Heltec Vision Master E213

A countdown display built on the **Heltec Vision Master E213** (ESP32-S3R8) development board. Shows the number of days remaining until a configurable target date on the 2.13" e-ink display, setting its clock once over WiFi and then sleeping until each midnight to conserve power.

## Hardware

- [Heltec Vision Master E213](https://heltec.org/project/vision-master-e213/) (ESP32-S3, 2.13" e-ink, WiFi/BLE)
- USB-C cable

## Prerequisites

- [PlatformIO](https://platformio.org/) (CLI or IDE plugin)
- Git

## Setup

### 1. Clone the repository

```bash
git clone https://github.com/Meandmybadself/E-Ink-Countdown-Screen.git
cd E-Ink-Countdown-Screen
```

### 2. Configure

No code changes are needed: WiFi and the target date are entered on the device (see [First-time setup](#first-time-setup)). Hardware and timing constants live in `src/config.h`.

### 3. Build and upload

PlatformIO downloads the display library ([heltec-eink-modules](https://github.com/todd-herbert/heltec-eink-modules), pinned in `platformio.ini`) on the first build.

Use the included helper script — it builds, polls `/dev/cu.usbmodem*` until the device appears, then flashes:

```bash
./upload.sh
```

**Entering download mode:**

1. Unplug the USB cable
2. Hold **BOOT** and **RST** at the same time
3. Plug the USB cable back in while still holding both buttons
4. Release **RST** (keep holding BOOT for another ~1 second, then release)

The board will enumerate as `/dev/cu.usbmodem*` and `upload.sh` will take it from there. If upload still fails, try the sequence again — some USB-C cables only carry power.

### 4. Monitor serial output

```bash
./monitor.sh
```

Polls for the device and starts `pio device monitor` as soon as it appears. Press the **RST** button on the board if you want to see a fresh boot log.

## First-time setup

1. Join the `Countdown` WiFi network and open `192.168.4.1`
2. Enter your WiFi credentials and the target date
3. The device connects, determines its timezone and the current time, draws the countdown, and sleeps

The timezone comes from an IP lookup (`ip-api.com`). If that fails (for example, behind a DNS blocker), the device uses the timezone of the phone or laptop used for setup.

To start over, press **RST**, then immediately hold **BOOT** (GPIO 0) for 3 seconds. (Holding BOOT *while* pressing RST enters download mode instead.)

## How it works

1. Sleeps until just after local midnight (DST-aware)
2. Wakes, calculates days remaining from its own clock, and redraws the display
3. Sleeps again, with WiFi left off

Before every sleep, the unused LoRa radio is put to sleep and peripheral power (`Vext`) is switched off. The e-ink image stays visible. The battery percentage updates once a day, including while charging.

The clock keeps running through deep sleep, so there are no periodic resyncs. WiFi is used again only if the clock is lost (power loss or **RST**). If that sync fails, the display is left as is and the device retries every 4 hours.

Without resyncs, any drift in the ESP32's sleep clock accumulates, so the daily update can move away from midnight over time. Pressing **RST** resyncs it.

Timezone rules are compiled into `src/tz_table.h`. To pick up changes to DST laws, run `python3 scripts/gen_tz_table.py` and reflash.

## Project structure

```
countdown2/
├── src/
│   ├── main.cpp          # Application logic
│   ├── clock.cpp         # Timezone lookup, NTP sync, midnight math
│   ├── power.cpp         # LoRa and peripheral power-down for sleep
│   ├── tz_table.h        # Generated timezone rules
│   └── config.h          # Hardware and timing constants
├── scripts/              # Timezone table generator
├── platformio.ini        # PlatformIO build configuration
└── docs/
    └── PRD.md            # Product requirements document
```
