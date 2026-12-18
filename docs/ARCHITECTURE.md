# Architecture

All display targets import `modules/display.yaml`. ESPHome creates the LVGL screen, display buffer and input device. Edit the shared headers in `components/mimo/`. ESPHome copies them into the generated C++ project on each build.

## Where to make a change

| Concern | Owner |
| --- | --- |
| Provider callbacks, voice commands and device side effects | `app.h` coordinates the models and preserves the entry points used by YAML and the simulator. |
| Voice state and timeouts | `assistant.h` accepts events and returns commands. |
| Tap, drag and swipe recognition | `gesture.h` tracks one contact. `controls.h` maps it to a slider edit or an action. The settings views share the track geometry. |
| Page transitions | `navigation.h` owns the active page, outgoing detail and slide position. |
| Display | `screen.h` owns the drawing surface, animation, partial redraws and view composition. Individual views draw through `paint.h`. |
| First boot and reset | `onboarding.h` owns transitions, `setup-input.h` tracks confirmation gestures, and `setup-view.h` renders the QR and current step. |
| Persistent settings | `user-preferences.h` owns record keys, validation, defaults and writes. |
| Standby and diagnostics | `standby.h` and `metrics.h` own data. Their corresponding views render it. |

The optional [Tailscale profile](TAILSCALE.md) extends `device.yaml` with a separate build name, network component and diagnostics. Its IP sensor supplies a temporary device label. Only an Assist client can change voice availability.

## State and input

`assistant.h` is independent of LVGL and ESPHome. The state machine accepts monotonic millisecond timestamps. Unsigned time differences allow the device clock to wrap.

- Boot settles after 1.4 seconds. At rest the microphone mute takes priority, then the voice client's connection selects idle or disconnected.
- A tap in idle enters listening and emits `Start`. Speech recognition advances to thinking, then playback to speaking. Completion returns to rest. An interrupted interaction emits `Stop`; late progress events outside an active interaction are ignored.
- Disconnect or mute cancels an active turn. Errors remain visible for four seconds or until dismissed by a tap.
- Only rest states time out to sleep. The first tap wakes without starting capture. Connections can change while asleep.

`gesture.h` tracks the initial point, elapsed time and maximum movement since press. Recognition happens on release. A horizontal swipe requires 60 pixels and a horizontal displacement more than 1.5 times the vertical displacement. Leaving the 14-pixel tap tolerance cancels the tap even if the pointer doubles back. Slider drags capture their own input.

## Rendering

`animation.h` interpolates from the current pose when the state changes. Each transition snapshots the visible expression, including eyelids and overlay weights, so an event can interrupt even a wink or a half-finished error. A seeded idle scheduler adds a curious lean, wink or yawn after quiet intervals. A completed turn earns a nod. These gestures cannot start a voice session. Setting motion to zero suppresses the spontaneous movement while keeping the voice and state cues. The mouth uses separate attack and release times and blends between the curved and open shapes. `face.h` turns a pose into gradients, rounded strokes and arcs using `paint.h`. The Mimo, Kodor and Pixy renderers consume the same pose and overlays. Kodor approximates the Kodor orb with shaded circles and rim lights. Pixy quantizes shapes onto a pixel grid. A separate validated preference record holds the selected theme, active swatch and five editable hues. Edits commit on release, preserving the legacy settings layout.

LVGL runs a 16 ms animation timer. Unchanged poses skip redraws; facial updates invalidate only the central region. Transitions slide pages over 265 ms. SDL presents each LVGL flush, so the simulator uses a full-size RGB565 buffer to send a transition frame in one pass while retaining partial redraws. The simulator clips the panel to a circle. The device uses a quarter-screen buffer, the display driver's wire order and its physical circular aperture.

`settings-view.h` lays out controls within the usable chords of the circle. Settings apply during a drag and commit on release or navigation. Unchanged records skip the write. The original volume, brightness, motion, mute and timeout values retain their five-byte record. Language, wake preference, appearance and standby dial each use separate keys. If the stored layout changes, provide a migration or assign a new key in `user-preferences.h`.

## Clock

The platform supplies a UTC timestamp and local calendar through `App::sync_clock`. The simulator reads its host clock. [Firmware](../modules/clock.yaml) reads the ESPHome system clock, which SNTP and Home Assistant can both synchronize. `ClockSample` applies the user's quarter-hour offset with UTC calendar arithmetic. `ClockEditor` keeps changes in a draft until Save. A separate preference record preserves the existing standby dial and settings.

### Local reminders

- `schedule.h` owns relative timers, daily alarms and snoozes. Timers subtract unsigned tick deltas across wraparound. Alarms use local calendar minutes and suppress duplicates on the same date during a session.
- `schedule-editor.h` interprets taps. `time-tools.h` coordinates edits, preferences and the earliest local or remote countdown. `schedule-view.h` renders the controls and alerts.
- A local alert takes priority over voice. `chime.h` supplies 16 kHz mono samples. The firmware waits for the voice provider to release the speaker and retries partial writes. The simulator uses a separate SDL output device only during an audible alert.
- The eight-byte preference record holds three daily times, an enable mask and the sound choice. Timer ticks, audio playback and snoozes do not write to flash.

## Provider boundary

`App::on_command` routes `Start`, `Watch` and `Stop` to the offline simulator, the desktop voice bridge or the selected ESP32 adapter. Providers call `connected`, `listening`, `thinking`, `speaking`, `finished` and `failed` on the main loop. `set_amplitude` takes a normalized level from 0 to 1; without measurements the mouth uses a gentle periodic motion. Audio-task callbacks should hand off values to the main loop before touching the UI.

The simulator generates syllables and pauses. Hardware uses the direct ESPHome `speaker` path. A pipeline end can precede the last audio samples, so `modules/voice.yaml` observes the component until it stops running. `on_settings` wires panel brightness, software microphone mute and DAC volume. All ESP32 pins, credentials, codecs and network services are outside the host build.

Desktop adapters implement [VoiceProvider](../voice/provider.py). Each declares a stable ID and wake capability, maintains its own connection and supplies a turn coroutine. The common dispatcher handles volume, cancellation, end of stream and wake rejection before a microphone can open. The [display profile](../components/mimo/provider.h) maps IDs to labels. Firmware binds its own profile at boot and keeps ESPHome out of desktop builds.

## Conversation ownership

`Conversation` tracks the idle window on the LVGL loop across both platforms. A successful turn starts the window after playback. A wake-only timeout never extends it. Ending or expiring a session also retires an armed wake subscription, since the old identifier may already be on the server. The next subscription obeys the existing wake preference.

The desktop bridge sends an `F` frame to release provider context. Assist takes the identifier from `run-start` or the final `intent_output` and commits it only after a clean run and audio drain. The board uses ESPHome's native Assist ID and reset method. Hermes generates a random 128-bit session ID for the chat endpoint only. The ESP32 worker rotates it when the next recording takes ownership of the job. Neither platform stores a transcript locally.

## Desktop voice bridge

`make dev-voice` launches the same simulator executable through `voice/__main__.py`. A private inherited socket pair connects the two processes. Without that descriptor the simulator runs its offline provider. Neither mode changes the firmware.

- `simulator/voice-bridge.h` polls on the LVGL thread. Each three-byte frame contains an operation, turn number and value. Start, watch, stop and volume travel to the helper. A listening event promotes the existing watch to a conversation. The device driver queues a manual start until the previous microphone stream stops. Connection, thinking, playback level, completion and error travel back. The turn number rejects old events after cancellation.
- `voice/transport.py` validates configuration, authenticates the WebSocket, lists pipelines and streams up to 16 MiB per TTS response. Only same-origin TTS proxy URLs are accepted. Redirects are disabled.
- `voice/assist.py` coordinates reconnects, desktop commands, the active turn and playback. It assigns increasing request IDs and reserves the following ID for unsubscription.
- `voice/pipeline.py` owns a single run's bounded queue, wake and capture deadlines, PCM framing and ordered Assist events. Each PCM chunk is mono 16 kHz signed audio prefixed by the run's binary handler. Cancellation closes the audio device and retires the active run.
- When `run-start` advertises a streaming URL, `intent-progress` with `tts_start_streaming` starts playback. Otherwise `tts-end` provides the URL. A single task group waits for the Assist run and playback, cancelling both on error or interruption. Text deltas stay out of the event queue.
- `voice/stream.py` decodes WAV and MP3 in a worker. It feeds a bounded PCM queue so the device callback never waits on network data. Other formats use the complete in-memory response. `voice/timing.py` records only event times and the local processing flag.
- `voice/audio.py` owns the default audio devices. Audio callbacks hand PCM or RMS levels to the asyncio loop. Actual playback drives the speaking state until the output buffer drains. Neither a WebSocket run-end nor a synthetic timer determines the end of speech.

## Desktop Hermes prototype

`make dev-hermes` selects an alternative helper on the same inherited socket.
It shares the voice bridge frame protocol and desktop audio driver; only the
provider label and wake availability differ. `voice/hermes.py` owns bounded
capture, remote STT, a non-streaming Hermes chat turn and remote TTS. No
Home Assistant service or Kodor process is required. See [Hermes](HERMES.md)
for endpoint contracts, cancellation limits and experimental setup.

## ESP32 Hermes adapter

[`hermes.yaml`](../hermes.yaml) selects [one voice adapter](../modules/hermes.yaml) at build time. The shared [device package](../modules/device-base.yaml) owns board configuration, I²S, settings, SNTP and the display. The Assist profiles add ESPHome Voice Assistant and Home Assistant timer, card and clock feeds. Both paths use the same app commands, metrics and speaker chime.

The [Hermes component](../firmware/components/mimo_hermes) has three execution contexts.

- The microphone callback feeds bounded 20 ms energy windows in `pcm.h`. It publishes an endpoint or rejection. The main loop waits for the microphone to stop before handing off the recording.
- One FreeRTOS worker runs `protocol.h` over `https.cpp`. It sends multipart WAV, validates a single chat completion and converts the complete speech response in place. A model probe uses the same worker without starting the mic.
- `turn.h` runs on the main loop. It publishes progress to the app, handles short nonblocking writes and waits for the speaker to drain. Cancellation stops local audio, invalidates the request and ignores late results. The worker must release the shared PSRAM buffer before another recording can start.

## First boot

The platform supplies its supported profiles. After Wi-Fi, a desktop session can defer the connection until an explicit choice. The router closes the previous adapter before acknowledging the new selection. The bridge drops callbacks until it receives that acknowledgement. A successful connection commits the selected ID. The offline preview uses sample connection events, and firmware retains the ESPHome pairing instructions when there is no selectable adapter.

`device.yaml` and `factory.yaml` include the same `modules/hardware.yaml`. The factory and [public USB profiles](RELEASES.md) replace ESPHome's default captive portal with `factory/components/captive_portal`. ESPHome owns the radio, access point lifetime, settings storage and native API key. The component serves the embedded HTML, lists scan results and defers connection requests to the main loop. The on-connect callback verifies the selected SSID before persisting credentials.

During setup, `App` routes input exclusively to `SetupInput` and blocks voice activation. Losing contact or moving beyond the tap tolerance cancels reset confirmation. The screen and phone page introduce the device as Mimo. `setup-wifi.h` builds a temporary SSID and passphrase from separate random bytes at boot. The radio, QR and manual setup screen share those values. Discovery and the pairing instructions use ESPHome’s stable friendly name.

`factory/components/captive_portal/page.py` inlines `style.css` and `setup.js` into `index.html` during code generation. The phone receives a single offline response. `scripts/preview-setup.py` uses the same builder on loopback with sample data. A private socket pair sends single-character events to `simulator/setup-preview.h`. This path cannot configure Wi-Fi or talk to Home Assistant.

## Regression checks

- `make test` builds each `tests/*-test.cpp` independently. Exercise pure transitions, time wraparound and input boundaries here.
- `make build-hermes` followed by `make test-hermes` exercises the firmware protocol against a fake HTTP transport using the build’s ArduinoJson headers.
- `make smoke` runs the SDL scenarios in `tests/smoke/`. Use real input for control paths and wait for observable states. The runner checks restored preferences in a fresh process and exercises setup in both languages.
- `make test-voice` uses `tests/voice_fixture.py` for loopback HTTP, WebSocket and virtual audio. The suites cover push-to-talk, wake detection and configuration.
- After `make build-factory`, run `uv run --locked python -m unittest discover -s tests -p 'test_installer.py'` to verify the public image and compare the embedded page with the preview.
