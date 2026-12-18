# Experimental Hermes voice

Mimo connects directly to a Hermes profile using its configured speech providers.
Use the [personal ESP32 image](#esp32-personal-profile) or the [desktop simulator](#macos).
Neither requires Home Assistant or Kodor.

## Server contract and limitations

- Hermes API server: `GET /v1/models` and `POST /v1/chat/completions`, one user
  message, `stream: false`, complete `finish_reason: stop` only. This follows
  Kodor's text contract, not its companion pairing/channel protocol.
- [Hermes Audio API](https://github.com/axAilotl/hermes-audio-api) is a community
  plugin, listed in the Hermes marketplace at commit
  `079c6c21e73257c34247e8314c0f0aa4270d1f5f`. It exposes OpenAI-compatible
  `POST /v1/audio/transcriptions` (multipart WAV) and `POST /v1/audio/speech`
  (JSON, WAV on desktop or PCM on the board) using the profile's STT and TTS. It uses private Hermes
  helpers and is experimental. Verify the installed plugin and Hermes version
  before using. It listens separately from the text server by default.
- The native desktop dashboard exposes different authenticated audio routes;
  live call support is not a generic gateway `/v1` call API. This prototype is
  push-to-talk with local silence endpointing, not a full-duplex live call.
- Kodor's Whisper/Canary, Piper and Silero engines could be reused later for
  offline speech but require separate models/native runtimes. They are not
  needed here. No new Mimo dependency or model is introduced.

## Configure Hermes

Use an isolated, least-privilege profile with working STT and TTS (`hermes tools`,
Voice). Enable the Hermes API server with its own API key, then install the
community audio plugin in that profile if you accept its experimental status:

```sh
hermes plugins install axAilotl/hermes-audio-api --enable
hermes config set AUDIO_API_KEY "$(openssl rand -hex 24)"
```

Keep listeners on loopback. On a remote server, prefer an SSH tunnel or a trusted
HTTPS reverse proxy restricted to the intended routes, with separate credentials.
Do not expose the general Hermes API to the internet. For example, if the profile
uses default ports, run on the Mac:

```sh
ssh -N -L 8642:127.0.0.1:8642 -L 8643:127.0.0.1:8643 user@hermes-host
```

Restart the gateway according to your deployment after configuration. The plugin
requires ffmpeg when the configured TTS provider cannot directly output WAV.

## ESP32 USB release

The [prebuilt Hermes image](RELEASES.md) collects connection settings on the device’s local phone page. Use it for USB installation without compiling secrets into a private binary. The following personal profile instead supports encrypted OTA and uses build-time settings.

## ESP32 personal profile

Use this experimental build on a private **Waveshare ESP32-S3-Touch-AMOLED-1.75C**.
It boots directly into Hermes. The public installer, factory QR and other personal
profiles still use Assist. Switching providers on the board requires a different build.

1. Set up Hermes as above and install **ffmpeg on the Hermes host** for PCM conversion.
   Route the two API bases through an HTTPS proxy reachable from the board's Wi-Fi.
   Restrict access to the routes above. The hostname and chain must validate against
   the ESP-IDF certificate bundle. A loopback SSH tunnel on your Mac is only useful
   for the desktop client.
2. Follow steps 1 and 2 of [first installation](HARDWARE.md#first-installation)
   to configure Wi-Fi and verify the board and flash capacity. Keep the ESPHome
   API key for encrypted OTA. Append four entries to the ignored `secrets.yaml`.

   ```yaml
   hermes_chat_url: "https://chat.example.com/v1"
   hermes_audio_url: "https://audio.example.com/v1"
   hermes_chat_key: "REPLACE_WITH_PROFILE_API_KEY"
   hermes_audio_key: "REPLACE_WITH_AUDIO_API_KEY"
   ```

3. Set `hermes_model` under `substitutions` in [hermes.yaml](../hermes.yaml) to the ID reported by
   `GET /v1/models` (default `hermes-agent`). Both endpoints must end in `/v1`.
   For isolated networks, set `mimo_ntp_server` under `substitutions` to a reachable
   time server. The device waits for valid time to check certificate dates.
4. Build and install over USB. Substitute the actual port. To update later, use
   `make ota-hermes HOST=mimo-hermes.local`.

   ```sh
   make build-hermes
   make flash-hermes PORT=/dev/cu.usbmodem101
   ```

**Keep the generated files private.** The build embeds Wi-Fi and bearer credentials
in the image. Use a restricted Hermes profile. Revoke the keys if a device or
image is lost. Credentials are never entered on the phone page.

### Talking to the board

The connection indicator confirms Wi-Fi, a valid clock and an authenticated model
lookup. Audio services are first exercised when you speak. Tap the face or press
BOOT once, speak and pause. Tap again to interrupt. Mute and local time alerts
also stop a turn. Wake detection stays off. [Follow-up questions](SIMULATOR.md#conversation-memory) use
the same temporary `X-Hermes-Session-Id` on authenticated chat requests. Enable
`API_SERVER_KEY` and session storage on a Hermes server that supports this header.
Audio and model discovery requests never carry the session ID.

- The mic records mono 16 kHz. Six consecutive 20 ms frames must meet
  `hermes_speech_threshold` (RMS amplitude, default 400). Adjust this and
  `hermes_silence_ms` (default 700) in `hermes.yaml` for the room. Five seconds
  without speech or 15 seconds without an endpoint discards the recording.
- The worker sends one WAV, one chat prompt and one synthesis request. Text is
  limited to 4096 UTF-8 bytes per message and JSON responses to 32 KiB.
  Mimo accepts up to 60 seconds (2,880,000 input bytes) of raw 24 kHz mono
  signed 16-bit PCM, incrementally converting it to 16 kHz. The 32 KiB playback
  queue reuses the 480,000-byte capture allocation; playback begins with 8 KiB
  (256 ms) queued, or at EOF for shorter responses. Backpressure bounds memory.
  The synthesis-complete metric now denotes the first playable buffer, and
  the audio metric the first bytes accepted by the speaker. Playback completion
  still waits for validated HTTP completion and speaker drain.
  Audio and transcripts stay out of flash and logs.
- The community Audio API synthesizes and converts a complete file before
  streaming it in 64 KiB chunks with Content-Length. Mimo overlaps download
  and playback, not server-side synthesis. No new API or request retry is needed.
  An interrupted or malformed response can already have produced audible audio;
  stop locally and report failure rather than replaying the request.
- Failed requests trigger a fresh catalog check after 10 seconds. A cancelled
  request can finish on the server. Mimo discards late audio and never automatically
  repeats a command. Check a tool's effect before repeating it yourself.

### Board checklist

Physical verification is pending. With Home Assistant offline, cold boot and wait
for the Hermes indicator. Ask a harmless short question, verify the audible reply,
mouth motion and return to idle. Interrupt during capture, chat and playback.
Check mute, a local timer interrupting speech, a wrong key, Wi-Fi loss and recovery.
Confirm no stale reply or duplicate action and measure first audio and free memory.
Compare short and long replies with a throttled proxy; verify underrun recovery,
interruption during download and cancellation with a full playback queue.

## macOS

In the Mimo checkout (Apple Silicon supported by the existing uv lock):

```sh
brew install uv sdl2
make setup
umask 077
touch .env
chmod 600 .env
```

Add these values to the ignored `.env` without overwriting any existing HA settings:

```dotenv
HERMES_CHAT_URL=http://127.0.0.1:8642/v1
HERMES_AUDIO_URL=http://127.0.0.1:8643/v1
HERMES_CHAT_KEY=REPLACE_WITH_PROFILE_API_KEY
HERMES_AUDIO_KEY=REPLACE_WITH_AUDIO_API_KEY
HERMES_MODEL=hermes-agent
```

Use the model actually advertised by your profile. Environment variables override
`.env`. HTTP is accepted only on loopback; use trusted HTTPS otherwise. No keys are
sent over the inherited UI socket. Check connection with the profile model catalog;
this does not prove STT/TTS are working until a real turn succeeds.

```sh
make dev-hermes
```

Allow microphone access in System Settings → Privacy & Security → Microphone.
Tap or press Space to speak, then pause for 0.7 seconds. Tap again or press Space
to cancel; mute also cancels. Wake detection is intentionally unavailable. Set the
spoken language and voice in Hermes; the Mimo interface language remains separate.
Volume and mouth amplitude use the existing desktop audio driver, and completion
occurs after actual playback. The connection view identifies Hermes. Metrics use
the existing mark events. Mimo does not save transcripts or audio locally; Hermes
and its selected providers may process or retain them according to their settings.

Cancellation closes the microphone/HTTP client or playback locally and suppresses
late callbacks. A remote Hermes tool may still execute after the client disconnects;
there is no guaranteed remote rollback/cancel contract in this prototype. Do not
retry an uncertain request automatically. No pairing, native live calls, tool
catalog, notifications or remote revocation are included.

## Checks

```sh
make test
# After configuring the ESP32 profile
make build-hermes
make test-hermes
uv run --locked python -m unittest discover -s tests -p 'test_hermes_firmware.py' -v
make smoke
make test-voice
# Isolated provider suite, no simulator build required:
uv run --locked --group voice python -m unittest discover -s tests -p 'test_voice_hermes.py' -v
```

The firmware tests use simulated audio and HTTP responses. Linux CI also runs
`make test-voice` for both desktop providers. Loopback fixtures exercise complete turns, authentication, redirects,
partial replies, cancelled capture, cancelled chat and cancelled playback, and wake
refusal. They do not demonstrate live Hermes interoperability or macOS audio.
