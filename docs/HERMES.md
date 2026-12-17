# Experimental desktop Hermes provider

Mimo connects directly to a Hermes profile using its configured speech providers.
Home Assistant and Kodor are not required. The offline simulator and `make dev-voice`
(Assist) remain unchanged; ESP32 firmware is not affected.

## Server contract and limitations

- Hermes API server: `GET /v1/models` and `POST /v1/chat/completions`, one user
  message, `stream: false`, complete `finish_reason: stop` only. This follows
  Kodor's text contract, not its companion pairing/channel protocol.
- [Hermes Audio API](https://github.com/axAilotl/hermes-audio-api) is a community
  plugin, listed in the Hermes marketplace at commit
  `079c6c21e73257c34247e8314c0f0aa4270d1f5f`. It exposes OpenAI-compatible
  `POST /v1/audio/transcriptions` (multipart WAV) and `POST /v1/audio/speech`
  (JSON, WAV response) using the profile's STT and TTS. It uses private Hermes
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
catalog, notifications, remote revocation or ESP32 changes are included.

## Checks

```sh
make test
make smoke
make test-voice
# Isolated provider suite, no simulator build required:
uv run --locked --group voice python -m unittest discover -s tests -p 'test_voice_hermes.py' -v
```

The existing Linux CI `make test-voice` discovers the new test module along with
Assist tests. Loopback fixtures exercise complete turns, authentication, redirects,
partial replies, cancelled capture, cancelled chat and cancelled playback, and wake
refusal. They do not demonstrate live Hermes interoperability or macOS audio.
