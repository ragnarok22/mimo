# Waveshare ESP32-S3-Touch-AMOLED-1.75C

**Build verified; physical validation pending.** The target is the enclosed 1.75C, SKU 33691 or 33692, with or without a battery. Start with USB-C power and a data-capable cable.

## Identification and evidence

The [1.75C product documentation](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C) specifies an ESP32-S3R8 (dual-core LX7, up to 240 MHz), 8 MB PSRAM, 32 MB external flash, 2.4 GHz Wi-Fi, Bluetooth LE, a 1.75-inch 466 × 466 round CO5300 AMOLED, capacitive touch, two microphones, integrated speaker, QMI8658 IMU and AXP2101 power management. Mimo uses Wi-Fi and USB power. Bluetooth and battery operation are outside this release.

Do not select the [non-C 1.75](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75). It is listed with 16 MB flash and [ESPHome's non-C display preset](https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/mipi_spi/models/waveshare.py) resets GPIO39. The **1.75C resets GPIO1**.

Pin assignments below come from Waveshare's [1.75C schematic, sheet 1](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) and [board pin header](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/examples/arduino/libraries/board_config/pin_config.h). There are two naming discrepancies worth checking on a real unit:

- **Flash:** Waveshare's [ESP-IDF LVGL defaults](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/examples/esp-idf/02_lvgl_demo_v9/sdkconfig.defaults) and product page agree on 32 MB. The schematic labels the flash `XM25QH128DHIQT` (128 Mbit / 16 MB). Mimo targets 32 MB and uses octal PSRAM at 80 MHz. Confirm the flash ID before installing this partition layout.
- **Touch:** Waveshare specifies CST9217. The [ESPHome `cst9220` driver](https://esphome.io/components/touchscreen/cst9220/) probes both CST9217 and CST9220. Controller ID, orientation and offsets need a bench check.

| Function | ESP32-S3 GPIOs | Configuration |
| --- | --- | --- |
| CO5300 QSPI | SCLK 38, D0–D3 4/5/6/7, CS 12, reset 1 | RGB565, 80 MHz, column offset 6; TE 13 unused |
| Shared I²C | SDA 15, SCL 14 | 400 kHz |
| Capacitive touch | IRQ 11, reset 2 | `0x5A`, both axes mirrored |
| I²S clocks | MCLK 16, BCLK 9, LRCLK 45 | Shared 16 kHz, 16-bit bus |
| ES7210 microphone ADC | MCU DIN 10 | `0x40`, left channel for both providers |
| ES8311 playback | MCU DOUT 8, PA enable 46 | `0x18`, mono, amplifier off at rest |
| BOOT | 0 | Active-low, pull-up, 30 ms debounce |
| AXP2101 | Shared I²C | `0x34`, VBUS-good diagnostic; PWR is managed by the PMIC |
| Native USB-C | D− 19, D+ 20 | USB Serial/JTAG |

The column offset, touch transform and audio starting values follow the operating assumptions of [Pocket Assistant](https://github.com/slampton/esphome-pocket-assistant/blob/main/boards/waveshare_175c.yaml). Mimo uses [ESPHome's shared half-duplex bus](https://esphome.io/components/i2s_audio/) because it only needs capture followed by playback. The board has two microphones; this first pipeline takes one mono channel. No beamforming or echo cancellation is claimed.

ESPHome warns about strapping pins GPIO0, GPIO45 and GPIO46. These are fixed board connections. Keep BOOT released for a normal startup. ESPHome requires ESP-IDF experimental large-flash support for OTA with 32 MB. The firmware reads [AXP2101 status](https://github.com/lewisxhe/XPowersLib/blob/master/src/XPowersAXP2101.hpp), dims the panel during UI sleep and gates the speaker amplifier. It leaves the PMIC's regulator and charging policy at board defaults. UI sleep keeps the MCU, network and touch active.

## First installation

These steps install the personal Assist profile. For [standalone Hermes](HERMES.md#esp32-personal-profile), complete steps 1 and 2 here, then follow the Hermes guide. For a device you plan to give someone, follow the [QR setup guide](SETUP.md#prepare-a-unit-over-usb) and use only the flash identification check below.

1. Run `make setup`. Edit `wifi_ssid` and `wifi_password` in the generated `secrets.yaml` for a 2.4 GHz network. Keep the random `api_key` and `fallback_password`. `secrets.example.yaml` documents the keys; the generator replaces its placeholders. Back up the local file for future updates.
2. Connect the board and identify its port, for example with `ls /dev/cu.usbmodem*`. Substitute the actual path:

   ```sh
   uv run esptool --chip esp32s3 --port /dev/cu.usbmodem101 flash-id
   ```

   Check for 32 MB. If the chip reports less, reconcile the board revision and partition size before flashing.
3. Run `make build`, then `make flash PORT=/dev/cu.usbmodem101`. `flash` builds incrementally and uploads over USB. Use `make logs PORT=/dev/cu.usbmodem101` to inspect startup. If no port is specified, Make selects the first matching USB modem or Linux ACM device.
4. If station Wi-Fi fails, join **Mimo Setup** using `fallback_password` and open `http://192.168.4.1/` to provision Wi-Fi. Wi-Fi and API reboot timeouts are disabled so the device can show its disconnected state.
5. In Home Assistant, add the ESPHome integration for `mimo.local`, supply `api_key`, and configure an [Assist pipeline](https://www.home-assistant.io/voice_control/) with speech-to-text, conversation and text-to-speech. A local pipeline is sufficient. The settings indicator reflects the voice client's connection, not just Wi-Fi.
6. Tap the idle face or press BOOT once to start push-to-talk. The pipeline detects the end of speech. Tap or press again to interrupt. Software mute blocks starts and mutes the ESPHome microphone.
7. Run `make ota HOST=mimo.local` for later updates. [Encrypted OTA](https://esphome.io/components/ota/esphome/) uses the same key as the native API. Use an IP address if mDNS is unavailable. `make logs PORT= HOST=mimo.local` forces network logs.

## Time without Assist

All firmware profiles share one [SNTP source](../modules/clock.yaml). The default server is `pool.ntp.org`. To use a local server, override `mimo_ntp_server` under `substitutions` in the top-level YAML before building. The paired Home Assistant time source remains available on an isolated LAN.

After a cold boot, the device needs a valid time source. Once synchronized the system clock continues through network and voice outages. [Choose a time zone](SIMULATOR.md#time-zone) on the device. Automatic mode uses the build system's zone until Home Assistant supplies one. The public build starts in UTC.

## Physical checks still required

- Confirm flash capacity, PSRAM detection, cold boot, USB enumeration and the I²C device addresses.
- Verify black level, colors, centered edges, brightness control, touch direction and swipe recognition across the full circle.
- Test actual capture level and channel, speaker output, clock handoff, interruption, voice errors, reconnection and long-turn stability with Home Assistant.
- [Test Hermes](HERMES.md#board-checklist) with Home Assistant offline, including the first connection after cold boot, interruption and loss of Wi-Fi.
- Test the local chime at low volume, including a timer ending during capture, wake detection or playback. Verify dismissal releases the speaker and voice can start again.
- Check amplifier standby, USB status, sleep/wake, settings after power loss, captive provisioning and encrypted OTA. Measure frame pacing and memory while streaming before tuning.
