# Third-party notices

Mimo's original sources are covered by [LICENSE](LICENSE). The reference projects below were studied for engineering patterns and board facts. Their source trees, artwork, media, models and firmware are not bundled here. The face is procedurally drawn; `assets/mimo.png` contains native simulator captures.

## References

- [Pocket Assistant](https://github.com/slampton/esphome-pocket-assistant), copyright 2026 Sean Lampton, [Apache-2.0](https://github.com/slampton/esphome-pocket-assistant/blob/main/LICENSE). Primary reference for 1.75C display offset and timing, touch transforms, codec routing, amplifier control, PMIC behavior and cache tuning.
- [RealDeco/xiaozhi-esphome](https://github.com/RealDeco/xiaozhi-esphome), copyright 2025 RealDeco, [MIT](https://github.com/RealDeco/xiaozhi-esphome/blob/main/LICENSE). Modular board packages, Assist event sequencing and playback completion.
- [AURA](https://github.com/MarcoFre/AURA---ESP32-S3-1.85inch-Round-LCD-Development-Board), copyright 2026 MarcoFre, [MIT](https://github.com/MarcoFre/AURA---ESP32-S3-1.85inch-Round-LCD-Development-Board/blob/main/LICENSE). Blink scheduling, voice phases, speech smoothing and touch interaction.
- [Waveshare 1.75C examples and hardware files](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C), [Apache-2.0](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/LICENSE). Pin and memory references are linked in [Hardware](docs/HARDWARE.md).

## Dependencies and redistribution

Tools and frameworks are installed from upstream during setup and compilation. Their licenses continue to apply independently of Mimo's source license.

| Project | Terms |
| --- | --- |
| [ESPHome 2026.11.3](https://github.com/esphome/esphome/tree/2026.11.3), copyright 2019 ESPHome | [GPLv3 for C/C++ runtime, MIT for Python and other files](https://github.com/esphome/esphome/blob/2026.11.3/LICENSE) |
| [ESPHome Tailscale v0.5.38](https://github.com/Csontikka/esphome-tailscale/tree/aefca52d892d42d6f39018a3b3a05cec6e0824f6), optional personal profile | [MIT, Csontikka](https://github.com/Csontikka/esphome-tailscale/blob/aefca52d892d42d6f39018a3b3a05cec6e0824f6/LICENSE), [MicroLink MIT, Cameron Malone](https://github.com/Csontikka/esphome-tailscale/blob/aefca52d892d42d6f39018a3b3a05cec6e0824f6/microlink/LICENSE), [WireGuard lwIP terms, Daniel Hope](https://github.com/Csontikka/esphome-tailscale/blob/aefca52d892d42d6f39018a3b3a05cec6e0824f6/microlink/components/microlink/components/wireguard_lwip/LICENSE) |
| [ESP-IDF 5.5.6](https://github.com/espressif/esp-idf/tree/v5.5.6) | [Apache-2.0 and component-specific terms](https://github.com/espressif/esp-idf/blob/v5.5.6/LICENSE) |
| [LVGL 9.6.0](https://github.com/lvgl/lvgl/tree/v9.6.0), copyright 2025 LVGL Kft | [MIT](https://github.com/lvgl/lvgl/blob/v9.6.0/LICENCE.txt) |
| [Montserrat Latin 500](https://www.npmjs.com/package/@fontsource/montserrat/v/5.3.1), copyright 2011 The Montserrat Project Authors, bundled as WOFF for Spanish glyphs | [SIL Open Font License 1.1](assets/fonts/OFL.txt) |
| LVGL's built-in [Montserrat](https://github.com/JulietaUla/Montserrat/blob/master/OFL.txt) and [Font Awesome Free 5](https://github.com/FortAwesome/Font-Awesome/blob/5.x/LICENSE.txt) font data | SIL Open Font License 1.1 |
| [aiohttp](https://github.com/aio-libs/aiohttp) (desktop voice) | Apache-2.0 AND MIT |
| [python-dotenv](https://github.com/theskumar/python-dotenv) (desktop voice) | BSD-3-Clause |
| [yarl](https://github.com/aio-libs/yarl) (desktop voice) | Apache-2.0 |
| [Pyminiaudio](https://github.com/irmen/pyminiaudio) (desktop voice) | MIT |
| [SDL2](https://github.com/libsdl-org/SDL/tree/SDL2) | [zlib](https://github.com/libsdl-org/SDL/blob/SDL2/LICENSE.txt) |

Firmware and host executables link ESPHome's GPLv3 runtime. When distributing such builds, comply with GPLv3 for the combined work, including providing the license and corresponding source with build instructions. Retain applicable copyright, license and notice files for linked libraries, fonts and board components. This repository distributes source rather than prebuilt executables.
