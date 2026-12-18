# Mimo roadmap

**17 December 2026** · [Linux checks](https://github.com/ragnarok22/mimo/actions/workflows/checks.yaml)

The desktop simulator can switch between Assist and Hermes. The ESP32 uses a dedicated build for each provider. The [experimental Hermes image](HERMES.md#esp32-personal-profile) connects directly without Home Assistant. **Physical validation on the Waveshare ESP32-S3-Touch-AMOLED-1.75C is pending.**

## ✅ Implemented

| Feature | What works today |
| --- | --- |
| [Desktop Assist](SIMULATOR.md#live-desktop-voice) | Push-to-talk, interruption, [server-side wake detection](WAKE-WORD.md), streaming playback and mouth movement driven by audio. |
| [Expressions](ARCHITECTURE.md#rendering) | Spontaneous winks, yawns and curious looks, smooth interruptions and a nod after a completed turn. |
| [Personalization](SIMULATOR.md#settings) | Mimo, Kodor and Pixy themes, five editable colors, adjustable motion, brightness and volume. Mimo remembers these settings and the selected language (English or Spanish). |
| [Standby](SIMULATOR.md#standby) | Digital and analog clocks or a sleeping face. The desktop uses the computer clock. Firmware uses SNTP and a configurable local offset. Assist adds Home Assistant time, timers and optional cards. |
| [Local reminders](SIMULATOR.md#local-timers-and-alarms) | Three timers, three daily alarms, snooze and optional chimes work independently of the voice provider. |
| [Diagnostics](SIMULATOR.md#metrics) | Recognition, agent, synthesis, first audio and total latency, plus render rate, memory, cancellations, errors and reconnects. |
| [Web installer](SETUP.md#install-from-the-browser) | Published in English and Spanish. Web Serial checks the chip and flash size. The installer verifies the factory image checksum. |

## 🟡 Partially implemented

| Area | Already in place | Missing |
| --- | --- | --- |
| [Voice providers](ARCHITECTURE.md#provider-boundary) | Shared commands and capabilities. Switch configured profiles in the simulator. Personal ESP32 images select Assist or Hermes at build time. | Switching profiles on the board without reflashing. |
| [First boot](SETUP.md#on-your-phone) | QR and Wi-Fi setup for factory Assist. The desktop can finish setup with either profile. The personal Hermes image skips Assist pairing. | The [Hermes USB release](RELEASES.md) accepts credentials on the phone. Verify on hardware and add provider selection to the universal installer. |
| [Power management](HARDWARE.md) | USB power detection through the AXP2101, display dimming and amplifier control. | Battery monitoring, charging behavior and sleep policy. Standby keeps the CPU and network active. |

## 🧪 Awaiting real-world tests

| Feature | Evidence so far | Remaining test |
| --- | --- | --- |
| [Hermes on ESP32](HERMES.md#board-checklist) | The personal profile compiles. Host tests cover capture, the three API calls with a fake transport, conversion, interruptions, speaker drain and reconnection. | With Home Assistant offline, verify a real spoken exchange, cancellation, Wi-Fi recovery, latency and memory on the board. |
| [Hermes on desktop](HERMES.md) | Push-to-talk uses the chat API and community Audio API plugin. Local tests cover complete turns, cancellation and errors. Wake detection is disabled. | Use a real Mac microphone, speaker and Hermes profile. Verify a spoken reply, interruption and reconnection without Home Assistant. |
| [1.75C firmware](HARDWARE.md#physical-checks-still-required) | Personal and factory images compile. [CI verifies the published installer and firmware download](https://github.com/ragnarok22/mimo/actions/runs/50043480879). | Flash over USB, complete QR setup and exercise display, touch, audio, Assist and recovery on the board. |
| [Tailscale](TAILSCALE.md#what-has-been-tested) | The optional personal image compiles with a placeholder key. The simulator displays a sample IP. | Enroll a device, connect from Home Assistant, switch Wi-Fi networks and compare direct and relayed voice latency and memory use. |

## Software milestones

- [x] [#18](https://github.com/ragnarok22/mimo/pull/18) Share voice commands, lifecycle and wake capabilities.
- [x] [#19](https://github.com/ragnarok22/mimo/pull/19) Switch configured desktop providers in Settings and remember the selection.
- [x] [#20](https://github.com/ragnarok22/mimo/pull/20) Complete desktop first boot with either provider.
- [x] [#21](https://github.com/ragnarok22/mimo/pull/21) Sync over SNTP and set a time zone independently of Assist.
- [x] [#22](https://github.com/ragnarok22/mimo/pull/22) Add local timers, daily alarms and chimes.
- [x] Implement [direct Hermes push-to-talk on ESP32](HERMES.md#esp32-personal-profile). The hardware acceptance test remains open below.
- [x] [Support follow-up questions](SIMULATOR.md#conversation-memory). Retain a temporary provider session across turns, with a visible end control and configurable expiry. Verify continuity with live agents on the board.

## January 2027 · First hardware milestone

Use the [1.75C checklist](HARDWARE.md#physical-checks-still-required) and record the board revision, ESPHome version and measurements.

- [ ] Confirm the **1.75C** suffix and **32 MB** flash before installation. Check PSRAM, cold boot, display orientation and touch alignment.
- [ ] Complete a browser install, QR setup and Assist pairing. Check Wi-Fi recovery and saved settings after a restart. Test encrypted OTA separately on the personal profile.
- [ ] Complete the [Hermes board checklist](HERMES.md#board-checklist) with Home Assistant offline. Interrupt playback and verify the next turn starts cleanly.
- [ ] Calibrate microphone channels, gain and speaker levels. Check for false wake-ups after playback on the current half-duplex path. Evaluate acoustic echo cancellation for simultaneous capture and playback.
- [ ] Measure frame times and free memory during voice streaming. Compare the Hermes PCM-driven mouth motion with the synthetic Assist motion on the board.
- [ ] Compare local microWakeWord with Home Assistant detection for false activations, latency, bandwidth and memory use.
- [ ] Measure current during idle, listening, playback and standby. Validate the AXP2101, battery charging, deep sleep and wake sources.
- [ ] Run the Tailscale tests above and use the results to decide whether to keep the client on the device or use a gateway.

## Longer-term exploration

Consider additional boards once the 1.75C is stable. Keep display, codec and power mappings in separate board packages.
