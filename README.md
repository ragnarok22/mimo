# Mimo

Mimo is an experimental open-source voice companion for a 466 × 466 circular AMOLED. A tap starts a conversation; a second tap interrupts it. The eyes, mouth and settings are drawn in C++ with LVGL on both macOS and ESP32.

![Native simulator captures: idle, listening, thinking and settings](assets/mimo.png)

## Try it on an Apple Silicon Mac

Install [Homebrew](https://brew.sh/) and the Xcode Command Line Tools (`xcode-select --install`), then:

```sh
git clone https://github.com/ragnarok22/mimo.git
cd mimo
make setup
make dev
```

Setup installs missing `uv` and SDL2 tools via Homebrew, syncs the locked Python environment and generates local credentials for firmware builds. The first compilation downloads LVGL. The simulator runs locally without a board, microphone, network service or Home Assistant.

Click the face to try a simulated conversation. Drag left to open settings, then right to return. Press **1–9** for individual expressions, **Space** to talk or interrupt, and **Tab** for settings. See the [simulator guide](docs/SIMULATOR.md) for the full controls.

## Talk to your Home Assistant from the Mac

After setup, run `make dev-voice`. To skip the prompts, set `HA_URL` and `HA_TOKEN` in [`.env` in the project root](docs/SIMULATOR.md#optional-local-settings). Mimo asks only for the missing Home Assistant base URL or long-lived access token. It uses your preferred Assist pipeline, the Mac's default microphone and its speaker. No ESP32 is required.

Tap the face or press **Space**, ask a question and pause. Tap again to interrupt. The mouth follows the returned audio. Live requests can control devices exposed to Assist. Start with a question such as “What time is it?”

For hands-free use, configure a wake word in Home Assistant and press **W** in `make dev-voice`. An amber dot means the microphone is sending audio to Home Assistant while waiting. This setting starts off. See [Wake word](docs/WAKE-WORD.md) for the device controls and privacy details.

See [Live desktop voice](docs/SIMULATOR.md#live-desktop-voice) for permissions, optional configuration and troubleshooting. Use `make dev` for the offline simulator.

## Talk to Hermes (experimental)

Configure a Hermes profile with working speech-to-text and text-to-speech,
enable its API server and [Audio API plugin](https://github.com/axAilotl/hermes-audio-api),
then run `make dev-hermes` on the Mac. For a standalone board, build the
[personal Hermes firmware](docs/HERMES.md#esp32-personal-profile). Both use
push-to-talk and can run with Home Assistant offline.

## Follow-up questions

Assist and Hermes can [continue a conversation](docs/SIMULATOR.md#conversation-memory) on the desktop and ESP32. Tap again to ask a follow-up, or choose **End chat** to start fresh. The default idle timeout is two minutes.

## Set up a new Mimo

For a bare **Waveshare ESP32-S3-Touch-AMOLED-1.75C**, open the USB installer in [English](https://ragnarok22.github.io/mimo/) or [Spanish](https://ragnarok22.github.io/mimo/es/) on desktop Chrome or Edge. The experimental [factory install](docs/SETUP.md#install-from-the-browser) erases the entire device.

A pre-flashed unit greets you with **“Hi, I’m Mimo”**. Scan its QR to join a temporary network like **Mimo-Cloudy42**, choose your home Wi-Fi on the local phone page and add the discovered ESPHome device in Home Assistant. Try the whole flow on a Mac with `make dev-setup` and open the printed address on that Mac. The preview uses demo data.

![Native setup preview with a sample QR, the Home Assistant handoff and the ready screen](assets/setup.png)

See the [setup guide](docs/SETUP.md) for the phone page, pairing, reset and the separate USB image for sharing.

## Clock, timers and alarms

Open **Settings → connection status → Clock** to [set the time zone, run up to three local timers and manage three daily alarms](docs/SIMULATOR.md#local-timers-and-alarms). These work independently of voice. The device can synchronize time via SNTP.

## Display language

Tap **ES** beside the QR code or in Settings for Spanish. Tap **EN** for English, the default. Mimo remembers this choice. The phone page follows your browser and the spoken language follows your Assist pipeline or Hermes profile.

![Spanish setup, settings and first question in the native simulator](assets/languages.png)

## Device

The firmware targets the **Waveshare ESP32-S3-Touch-AMOLED-1.75C** with ESP-IDF and ESPHome. Follow the [hardware guide](docs/HARDWARE.md) before flashing. Personal profiles use `secrets.yaml`. The default and factory builds use Home Assistant Assist. The Hermes build connects directly over HTTPS.

For travel, the optional [Tailscale profile](docs/TAILSCALE.md) runs on the ESP32 and shows its tailnet IP on the device. Home Assistant needs a route to that address. This experimental build is for personal use. Distribute the QR image to other people.

**Status:** native simulator and ESP32 builds verified on Apple Silicon. Panel orientation, power, audio, provisioning, OTA and live voice behavior still require physical validation. The similarly named **1.75** has different wiring.

| Command | Purpose |
| --- | --- |
| `make help` | List commands with examples for USB and Wi-Fi |
| `make setup` | Install development dependencies and initialize secrets |
| `make dev` | Build and run the offline native simulator |
| `make dev-setup` | Preview first boot and the phone page with simulated Wi-Fi and Assist |
| `make dev-voice` | Run the native simulator with a microphone and Home Assistant Assist |
| `make dev-onboard` | [Connect a desktop voice profile after Wi-Fi setup](docs/SETUP.md#connect-a-desktop-profile) |
| `make dev-live` | [Switch between configured voice providers](docs/SIMULATOR.md#choose-a-voice-provider) |
| `make dev-hermes` | Run the native simulator with Hermes voice (experimental) |
| `make voice-check` | List Assist pipelines and configured voice services without activating the microphone |
| `make test-voice` | Check the live path with loopback Assist and Hermes with virtual audio devices |
| `make simulator` | Compile the simulator only |
| `make build` | Build personal USB and OTA images with your local credentials |
| `make build-hermes` | Build the personal [Hermes profile](docs/HERMES.md#esp32-personal-profile) |
| `make flash-hermes` / `make ota-hermes` | Install over USB or update this profile over Wi-Fi |
| `make test-hermes` | Run the firmware protocol tests after building Hermes |
| `make build-tailscale` | Build personal firmware with the pinned Tailscale client |
| `make flash-tailscale` | Install that profile over USB |
| `make ota-tailscale` | Keep that profile when updating over local Wi-Fi |
| `make build-factory` | Build the shared QR setup image without local secrets |
| `make flash-factory` | Build and install the QR setup image over USB |
| `make flash` | Build and flash over USB |
| `make ota` | Build and update over Wi-Fi |
| `make logs` | Open serial or network logs |
| `make test` | Run C++ logic and transition tests |
| `make smoke` | Exercise real SDL input, LVGL rendering and preference restoration |
| `make lint` | Check formatting, C++ syntax and all three ESPHome configurations |
| `make format` | Format C++ sources with clang-format |
| `make clean` | Remove build outputs |

## Firmware releases

[Choose a USB image](docs/RELEASES.md) for your board and profile. A new tag builds factory, Assist, Hermes and Tailscale images on Linux. The public files contain no personal credentials. Set up the selected profile on your phone after flashing.

## Help and contributions

See [Support](SUPPORT.md) for troubleshooting or [open an issue](https://github.com/ragnarok22/mimo/issues/new/choose) to report a bug or suggest a feature. Report vulnerabilities privately using the [security policy](SECURITY.md).

The [contributing guide](CONTRIBUTING.md) covers first changes, testing and pull requests. Please follow the [code of conduct](CODE_OF_CONDUCT.md).

[Architecture](docs/ARCHITECTURE.md) · [Development](docs/DEVELOPMENT.md) · [Roadmap](docs/ROADMAP.md)

## License

Mimo is independent and community-developed. Original sources are [MIT licensed](LICENSE). For reference projects and the licenses of linked runtimes, see [third-party notices](THIRD_PARTY_NOTICES.md).
