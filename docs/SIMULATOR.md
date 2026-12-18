# Desktop simulator

`make dev` compiles the ESPHome host target and opens a 466 × 466 SDL2 window. The slate corners are outside the active circle. Drag with the primary mouse button to emulate a finger. The simulator runs the same LVGL draw functions, gestures and state machine as the firmware.

| Input | Behavior |
| --- | --- |
| Click the idle face / Space | Start a simulated voice turn |
| Click during a turn / Space | Cancel listening, thinking or speech |
| Click while sleeping | Wake only |
| Drag left on the face | Open settings |
| Drag right off a slider track | Return to the face from any settings page |
| Tab / Escape | Toggle settings / return to the face |
| F12 | Save a BMP to `.esphome/snapshots/mimo-simulator/` |
| Close the window | Quit |

On some Mac keyboards use **Fn + F12**. A normal turn listens for 2.6 seconds, thinks for 1.8 seconds and speaks for 3.5 seconds. The mouth responds to a synthetic amplitude signal. The offline simulator neither records nor plays sound. Volume is stored for testing; brightness changes the on-screen preview.

## Conversation memory

In live voice mode, ask “What is the capital of Portugal?” and then “How many people live there?” Tap the face or use Space for each question. On the ESP32 you can also press BOOT. While **End chat** (**Finalizar chat**) is visible, follow-ups use the same provider session. Tap that button to start fresh. The button never activates the microphone.

<img src="../assets/conversation.png" width="260" alt="Mimo with End chat below the face">

The session expires after two idle minutes, measured from completion of the last turn. Override `mimo_conversation_seconds` under `substitutions` in the top-level YAML before compiling (0 to disable, up to 1800). Standby does not extend the window. Muting, cancelling a turn, losing the connection, an error, changing provider or restarting clears the local session. Existing wake-word settings still apply.

Mimo keeps a temporary identifier in RAM. The selected agent must support sessions. Ending a conversation stops reusing its ID and leaves any provider-side logs, long-term memory and completed actions under that provider’s control.

## Expression shortcuts

| Key | Expression | Key | Expression | Key | Expression |
| --- | --- | --- | --- | --- | --- |
| 1 | Booting | 2 | Idle | 3 | Listening |
| 4 | Thinking | 5 | Speaking | 6 | Sleeping |
| 7 | Muted | 8 | Disconnected | 9 | Error |

The number row cancels the timed turn and previews the chosen state. Booting and error automatically settle. Use **2** to restore the idle preview. Previewing mute does not change the stored microphone setting. If you muted the microphone in settings, turn it on there to start a turn.

## Settings

- Tap **ES** to use Spanish or **EN** to return to English. The same control is available on the QR screen in `make dev-setup`. The display keeps this preference separately from audio, brightness and animation. Choose the language for spoken requests in Home Assistant.

- Tap or drag the volume and brightness tracks. Open **Face & color** for the Mimo face, the Kodor orb or Pixy pixel art. Tap one of five independent swatches and drag the spectrum to change its hue. **Motion** controls all three themes. At zero Mimo still communicates state changes. Swipe right to see the result. Brightness has a 10% minimum. Animation scales idle and speech movement.
- Tap the microphone button to toggle mute. Tap the moon to cycle through 30 seconds, 1 minute, 5 minutes, 15 minutes and never.
- Tap the connection row to view device and provider details. With `make dev` the connection is simulated. With `make dev-voice` this indicator tracks the authenticated WebSocket. Use the back chevron to go up one level.
- To swipe home, start on a label or at the edge of the circle. A drag beginning on a slider belongs to that slider.

ESPHome stores desktop preferences at `~/.esphome/prefs/mimo-simulator.prefs`. For an independent session, run `ESPHOME_PREFDIR="$PWD/.build/preview" make dev`. To restore defaults, close the simulator and move its `.prefs` file aside.

## Choose a voice provider

Use `make dev-live` to load configured profiles without prompts. Set Assist credentials as described below or follow the [Hermes guide](HERMES.md). At least one valid configuration is required. With both configured, open **Settings → connection status** and tap the provider name to switch. The connection indicator follows the selected service.

![Assist and Hermes provider controls in the native simulator](../assets/voice-providers.png)

Mimo remembers the choice on this computer. Switching cancels local recording or playback and disables wake detection until you opt in again. It cannot undo a remote action. Only the selected service connects. If a profile is missing at launch, Mimo uses the first configured profile without overwriting the saved choice.

`make dev-voice` and `make dev-hermes` pin a single service. The offline simulator never reads service credentials. On the ESP32, choose the [Hermes profile](HERMES.md#esp32-personal-profile) or Assist at build time.

## Live desktop voice

For the experimental independent Hermes provider, see [Hermes desktop voice](HERMES.md). Assist remains the default.

1. In Home Assistant, open **Settings → Voice assistants**. Choose a preferred assistant with speech recognition, a conversation agent and text-to-speech. Test it in Home Assistant first. For Spanish, select a Spanish pipeline and a Spanish voice.
2. In your Home Assistant profile, open **Security → Long-lived access tokens** and create a token for Mimo. Keep it private. It grants the permissions of its owner. A non-admin user with access to the devices you want to control is a good choice.
3. From the checkout run `make setup` once, then `make dev-voice`. The command compiles the same native window and installs the optional Python audio and network packages with uv.
4. If prompted, enter the root URL of your Home Assistant (for example, `http://homeassistant.local:8123`) and paste the token into the hidden prompt. Input stays local to this launch. See [Optional local settings](#optional-local-settings) to skip either prompt. Use HTTPS with a trusted certificate when possible. Plain HTTP exposes credentials and audio to anyone who can intercept that traffic. Only use it on a trusted LAN.
5. Wait for **Connected**. Tap the face or press **Space** and allow microphone access when macOS asks. Say “¿Qué hora es?” and pause. If granting permission takes a while, start another turn.

Press **W** in live voice mode to toggle [server-side wake detection](WAKE-WORD.md). This streams audio even while the face sleeps. The live simulator starts with wake detection off on every launch.

The window shares settings with the offline simulator. Tap again or press **Space** on the face to cancel. Muting from settings also stops the current turn. Cancelling playback cannot undo a command that Home Assistant already executed. The number keys are disabled in live mode. The first tap while asleep only wakes Mimo.

In push-to-talk mode the default input opens after Assist starts a turn and closes at the end of speech, on cancellation, on disconnect or after 20 seconds. Mimo sends microphone audio to the configured Home Assistant, whose providers may use cloud services. The desktop client keeps audio in memory and does not log transcripts or persist recordings. Playback follows the volume slider. Mimo starts playing MP3 and WAV as samples arrive and animates the mouth from playback. Other supported formats load in full. The speaker can remain silent for actions with no spoken response.

### Lights change before the spoken answer

Run `make voice-check` to see the selected conversation agent and the local-command preference when available. After a spoken reply, `make dev-voice` prints one `Assist latency` line without transcripts, tool contents or URLs. Compare a slow request with a fast one using the same assistant.

| Field | What it measures |
| --- | --- |
| `local` | Whether Assist handled the intent locally. Recognition and speech synthesis may still use online providers. |
| `agent` | Time between intent start and the final answer. A device can change state during this interval. |
| `tool_result_to_answer` | First tool result to the final answer, when reported. The tool result may refer to a different action than the light. |
| `request_to_bytes` | Time waiting for the first bytes from the HA speech proxy. This can include server-side synthesis and network time. |
| `bytes_to_play` | First bytes to the first playback callback, including buffering, decoding and device startup. |
| `speech_end_to_play` | End of voice activity to the first playback callback. |

A missing event appears as `--`. Intervals can overlap when Assist streams an answer. The on-screen **Synthesis** value can be short even if the speech provider takes seconds to deliver audio. The TTS events may only announce a URL.

If `local=no` and `agent` dominates, check **Settings → Voice assistants → your assistant → Prefer handling commands locally** in Home Assistant. Recognized commands can then bypass the AI agent. For delays before the first audio bytes, compare the same command with another TTS engine. Use **Voice assistants → ⋮ → Debug** to compare the matching Assist run.

### Optional local settings

Add either or both values to `.env` in the project root:

```dotenv
HA_URL=http://homeassistant.local:8123
HA_TOKEN=YOUR_LONG_LIVED_ACCESS_TOKEN
```

`make dev-voice` and `make voice-check` look up each value in `.env` first, then `voice.local.toml`. They prompt only for missing or blank values. Use a Home Assistant long-lived access token for `HA_TOKEN`, not the ESPHome encryption key.

To select a specific Assist pipeline or configure credentials in TOML, copy the example from the project root:

```sh
cp -n voice.example.toml voice.local.toml
chmod 600 voice.local.toml
```

In `voice.local.toml`, set `url`, `token` or `pipeline` as needed. Omit `pipeline` to use the preferred assistant. Both files are ignored by Git and store credentials as plain text. Keep tokens out of commits, screenshots and ESPHome's `secrets.yaml`. Revoke them in your Home Assistant profile when finished.

### Troubleshooting

- **Assist failed (validation-error)** — run `make voice-check` to see the assistant Mimo selected, the Home Assistant preference, and each pipeline's speech-to-text and text-to-speech engines. This reads configuration only. It does not test provider availability or send audio. For a standard pipeline, replace any **None** entries under **Settings → Voice assistants**. Some agents handle audio directly. Save and start another turn. To use a different assistant, copy its `pipeline = "..."` line into `voice.local.toml` and restart `make dev-voice`.
- **Disconnected** — use the final base URL, without a dashboard path or login redirect. Ensure the Mac can reach the server and that any reverse proxy forwards WebSockets. The client reconnects automatically after network loss without replaying a request.
- **Authentication failed** — check the token, then restart. The client exits on rejected credentials.
- **No sound or speech** — check **System Settings → Privacy & Security → Microphone** for your terminal, the default macOS input and output, Mimo's mute and volume controls and the Assist debug trace. Common TTS formats include WAV and MP3. Audio must be available from the same Home Assistant origin through its TTS proxy and fit in 16 MiB.
- **Voice timeout** — speak after the first tap, check microphone permission and inspect the selected pipeline. A turn has a 20-second capture limit and a 60-second Assist processing limit.

The desktop client makes a direct [Assist pipeline](https://developers.home-assistant.io/docs/voice/pipelines/) request. It does not register an ESPHome device or supply a room. Name the target explicitly when testing home control.

## Standby

Use the moon in Settings to choose the idle delay, or Never. In **Face & color**, tap **Standby** to cycle Digital, Analog and the original sleeping face. The first tap wakes without starting a turn. Wake detection, when enabled, keeps its amber indicator and can wake Mimo into a conversation.

Press **6** in the offline simulator to preview the saved choice. On the board the clock appears once SNTP or a paired Home Assistant provides valid time. The device dims the panel, shifts the clock a few pixels each minute and leaves the CPU and network running. An active voice session never times out to standby.

The countdown ring shows the earliest running timer, including Assist timers on the ESP32. Paused timers are skipped. Assist completion still shows a 12-second visual notice. The desktop Assist client has no satellite timer feed.

### Local timers and alarms

Open **Settings → connection status → Clock**. The controls work in the offline simulator and stay available when a voice provider disconnects.

![Clock menu, countdown and daily alarm in the simulator](../assets/local-schedule.png)

- **Timers** — Choose one of three slots with the arrows. Adjust hours, minutes and seconds with **+** and **−**, then tap **Start**. Pause, resume or cancel each countdown independently. Changing the wall clock leaves the countdown unchanged.
- **Daily alarms** — Choose one of three slots, set the hour and minute in 24-hour time and tap **Enable** or **Save**. The bottom line shows the saved time. **Disable** also cancels a snooze. Alarms need a synchronized clock and follow the selected time zone. If the clock skips a minute, Mimo does not replay that minute later.
- **Sound** — Switch between visual alerts and a repeating chime at the configured speaker volume. Microphone mute is independent. Sound stops after one minute. The alert stays visible until you tap **Dismiss** or, for an alarm, **Snooze 5 min**.

An alert interrupts an active voice turn and pauses wake detection until dismissal. Daily alarm settings and the sound preference survive a restart. Active countdowns and snoozes live in memory. Local controls do not modify Assist timers or alarm cards.

### Time zone

Open **Settings → connection status → Clock → Time zone**. In automatic mode Mimo follows the computer or the firmware's local time zone. A paired Home Assistant can supply the device zone. To set a fixed offset, use the one-hour and 15-minute buttons, then tap **Save**. Edits start from UTC in automatic mode. For Paramaribo, tap **-1 h** three times for **UTC-03:00**. The back arrow discards changes.

![Time zone preview in the simulator](../assets/clock-zone.png)

The offset persists across restarts and never changes the host clock. Fixed offsets do not follow daylight saving. Select **Use automatic** and save to follow the platform again.

### Optional Home Assistant cards

In Home Assistant, look for the ESPHome action ending in `_standby_cards` for your Mimo. Send three short display strings from an automation. Replace the example action name and entity IDs with your own.

```yaml
action: esphome.mimo_standby_cards
data:
  alarm_text: "{{ states('input_text.next_alarm') }}"
  weather_text: "{{ states('weather.home') }}"
  home_text: "{{ states('input_text.home_summary') }}"
```

Use an empty string to hide a card. Each update replaces all three values. Keep each to 14 characters and use text suitable for anyone in the room. Cards rotate every 12 seconds, expire after an hour and are never written to flash. Refresh on change and at least every 30 minutes. The clock works without this automation.

## Metrics

Open **Settings → connection status → Metrics**. The upper rows show the current or most recent turn. A missing pair of events appears as `--`. The offline simulator can time a whole turn but has no speech services.

| Reading | Interval or source |
| --- | --- |
| Recognition | End of voice activity to final STT event |
| Agent | Intent start to intent end |
| Synthesis | TTS start to TTS end |
| First audio | End of voice activity to the desktop playback callback or the ESPHome TTS stream start event |
| Full turn | Tap or wake detection through playback completion, excluding wake-word waiting |
| Face FPS | LVGL render passes per second during the last full sampling interval on the awake face |
| Memory | Free internal 8-bit heap on ESP32, peak process RSS on desktop, in KiB |

Timings are measured locally as the events arrive. Audio buffering can add delay after the first audio event. Display refresh rate and physical speaker latency require separate bench measurements. The counters track completed turns, cancellations, provider errors, connection losses and reconnections for the current process only. No audio, transcript, credentials or metrics leave the device through this diagnostics feature.
