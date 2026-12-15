# Architecture

All display targets import `modules/display.yaml`. ESPHome creates the LVGL screen, display buffer and input device; `mimo::App` mounts a single drawing surface on its `stage` object. ESPHome copies the included headers into its generated C++ project. Edits belong in `components/mimo/`, never in `.esphome/`.

```text
simulator.yaml                           device.yaml / factory.yaml
SDL2 display + mouse                     CO5300 + CST9217 + BOOT
simulator/desktop.h                      modules/voice.yaml
simulator/simulated-voice.h              ESPHome voice_assistant
            \                              /
             commands and provider events
                          |
                App + Assistant + Touch
                          |
             Animation -> face / settings
                          |
                  LVGL 9 -> RGB565
```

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

`settings-view.h` lays out controls within the usable chords of the circle. `settings.h` stores five bytes in ESPHome preferences. Settings apply during a drag but commit on release, avoiding a flash write per frame. Change the preference key in `app.h` when changing the stored layout, or provide a migration.

## Provider boundary

`App::on_command` routes `Start`, `Watch` and `Stop` to the offline simulator, the desktop Assist bridge or the ESP32 Assist component. Providers call `connected`, `listening`, `thinking`, `speaking`, `finished` and `failed` on the main loop. `set_amplitude` takes a normalized level from 0 to 1; without measurements the mouth uses a gentle periodic motion. Audio-task callbacks should hand off values to the main loop before touching the UI.

The simulator generates syllables and pauses. Hardware uses the direct ESPHome `speaker` path. A pipeline end can precede the last audio samples, so `modules/voice.yaml` observes the component until it stops running. `on_settings` wires panel brightness, software microphone mute and DAC volume. All ESP32 pins, credentials, codecs and network services are outside the host build.

## Desktop Assist bridge

`make dev-voice` launches the same simulator executable through `voice/__main__.py`. A private inherited socket pair connects the two processes. Without that descriptor the simulator runs its offline provider. Neither mode changes the firmware.

- `simulator/assist-bridge.h` polls on the LVGL thread. Each three-byte frame contains an operation, turn number and value. Start, watch, stop and volume travel to the helper. A listening event promotes the existing watch to a conversation. The device driver queues a manual start until the previous microphone stream stops. Connection, thinking, playback level, completion and error travel back. The turn number rejects old events after cancellation.
- `voice/assist.py` authenticates with the Home Assistant WebSocket, assigns increasing request IDs, and streams mono 16 kHz signed PCM prefixed by the run's binary handler. Only events belonging to the current run reach its queue. Cancellation closes the audio device and unsubscribes. TTS URLs are restricted to the same origin, with redirects disabled.
- `voice/audio.py` owns the default audio devices. Audio callbacks hand PCM or RMS levels to the asyncio loop. Actual playback drives the speaking state until the output buffer drains. Neither a WebSocket run-end nor a synthetic timer determines the end of speech.


## First boot

`device.yaml` and `factory.yaml` include the same `modules/hardware.yaml`. Only the factory profile replaces ESPHome's default captive portal with `factory/components/captive_portal`. ESPHome owns the radio, access point lifetime, settings storage and native API key. The component serves the embedded HTML, lists scan results and defers connection requests to the main loop. The on-connect callback verifies the selected SSID before persisting credentials.

`onboarding.h` models first boot independently of LVGL. `setup-view.h` renders the current step. `app.h` handles the QR widget, touch input and gating voice activation until the user finishes setup. The screen and phone page introduce the device as Mimo. `setup-wifi.h` builds a temporary SSID and passphrase from separate random bytes at boot. The radio, QR and manual setup screen share those values. Discovery and the pairing instructions use ESPHome’s stable friendly name.

`scripts/preview-setup.py` serves the exact same page on loopback with sample data. A private socket pair sends single-character events to `simulator/setup-preview.h`. This path cannot configure Wi-Fi or talk to Home Assistant.
