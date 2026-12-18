# Mimo roadmap

**17 December 2026** · [main at 5ef2019](https://github.com/ragnarok22/mimo/commit/5ef2019f5bc797be0d5c217b43b5a0605e1546e9)

The simulator supports Home Assistant Assist and an experimental Hermes provider. **The ESP32 still requires Home Assistant for voice.** The next goal is to let users choose either provider during setup.

[Linux CI](https://github.com/ragnarok22/mimo/actions/runs/50043480454) passed the simulator checks, 38 voice tests with local servers and virtual audio, and all three firmware builds. **Physical validation on the Waveshare ESP32-S3-Touch-AMOLED-1.75C is pending.**

## ✅ Implemented

| Feature | What works today |
| --- | --- |
| [Desktop Assist](SIMULATOR.md#live-desktop-voice) | Push-to-talk, interruption, [server-side wake detection](WAKE-WORD.md), streaming playback and mouth movement driven by audio. |
| [Expressions](ARCHITECTURE.md#rendering) | Spontaneous winks, yawns and curious looks, smooth interruptions and a nod after a completed turn. |
| [Personalization](SIMULATOR.md#settings) | Mimo, Kodor and Pixy themes, five editable colors, adjustable motion, brightness and volume. Mimo remembers these settings and the selected language (English or Spanish). |
| [Standby](SIMULATOR.md#standby) | Digital and analog clocks or a sleeping face. The desktop uses the computer clock. The firmware gets time, timers and optional cards from Home Assistant. |
| [Diagnostics](SIMULATOR.md#metrics) | Recognition, agent, synthesis, first audio and total latency, plus render rate, memory, cancellations, errors and reconnects. |
| [Web installer](SETUP.md#install-from-the-browser) | Published in English and Spanish. Web Serial checks the chip and flash size. The installer verifies the factory image checksum. |

## 🟡 Partially implemented

| Area | Already in place | Missing |
| --- | --- | --- |
| [Voice providers](ARCHITECTURE.md#provider-boundary) | Shared commands, events and desktop audio. Choose Assist with `make dev-voice` or Hermes with `make dev-hermes`. | A common way to report capabilities, an in-app selector and a second firmware provider. |
| [First boot](SETUP.md#on-your-phone) | QR code and local Wi-Fi setup from a phone. Preview with `make dev-setup`. | Setup waits for Assist. Hermes users need to pair and finish setup without Home Assistant. |
| [Power management](HARDWARE.md) | USB power detection through the AXP2101, display dimming and amplifier control. | Battery monitoring, charging behavior and sleep policy. Standby keeps the CPU and network active. |

## 🧪 Awaiting real-world tests

| Feature | Evidence so far | Remaining test |
| --- | --- | --- |
| [Hermes on desktop](HERMES.md) | Push-to-talk uses the chat API and community Audio API plugin. Local tests cover complete turns, cancellation and errors. Wake detection is disabled. | Use a real Mac microphone, speaker and Hermes profile. Verify a spoken reply, interruption and reconnection without Home Assistant. |
| [1.75C firmware](HARDWARE.md#physical-checks-still-required) | Personal and factory images compile. [CI verifies the published installer and firmware download](https://github.com/ragnarok22/mimo/actions/runs/50043480879). | Flash over USB, complete QR setup and exercise display, touch, audio, Assist and recovery on the board. |
| [Tailscale](TAILSCALE.md#what-has-been-tested) | The optional personal image compiles with a placeholder key. The simulator displays a sample IP. | Enroll a device, connect from Home Assistant, switch Wi-Fi networks and compare direct and relayed voice latency and memory use. |

## Next software milestones

Start with the first six tasks in the simulator. Test the ESP32 voice path on the board.

- [ ] **Define a shared voice provider interface.** Test start, stop, disconnect and errors for both providers. Show wake controls only when the provider supports them.
- [ ] **Choose a provider in Settings.** Save the choice across restarts and show the active connection.
- [ ] **Complete first boot with either provider.** Let Hermes users pair after joining Wi-Fi without waiting for Assist.
- [ ] **Sync the clock over SNTP.** Let users set their time zone without Home Assistant.
- [ ] **Add local timers and alarms.** Keep them working when the voice provider disconnects.
- [ ] **Support follow-up questions.** Preserve conversation context across turns and let the user end the session.
- [ ] **Bring Hermes to the ESP32.** Complete a push-to-talk exchange and interrupt playback with Home Assistant offline.

## January 2027 · First hardware milestone

Use the [1.75C checklist](HARDWARE.md#physical-checks-still-required) and record the board revision, ESPHome version and measurements.

- [ ] Confirm the **1.75C** suffix and **32 MB** flash before installation. Check PSRAM, cold boot, display orientation and touch alignment.
- [ ] Complete a browser install, QR setup and Assist pairing. Check Wi-Fi recovery and saved settings after a restart. Test encrypted OTA separately on the personal profile.
- [ ] Calibrate microphone channels, gain and speaker levels. Check for false wake-ups after playback on the current half-duplex path. Evaluate acoustic echo cancellation for simultaneous capture and playback.
- [ ] Measure frame times and free memory during voice streaming. Test audio-driven mouth movement on the ESP32, which currently uses synthetic motion.
- [ ] Compare local microWakeWord with Home Assistant detection for false activations, latency, bandwidth and memory use.
- [ ] Measure current during idle, listening, playback and standby. Validate the AXP2101, battery charging, deep sleep and wake sources.
- [ ] Run the Tailscale tests above and use the results to decide whether to keep the client on the device or use a gateway.

## Longer-term exploration

Consider additional boards once the 1.75C is stable. Keep display, codec and power mappings in separate board packages.
