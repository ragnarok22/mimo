# Roadmap

## First hardware milestone

Validate the 1.75C against the [bring-up checklist](HARDWARE.md#physical-checks-still-required). Record controller revisions, channel routing, audio levels, touch transforms and frame times before adding more background work.

## Experiments for later

- **Local wake words** — compare [Home Assistant detection](WAKE-WORD.md) with on-device microWakeWord after measuring audio bandwidth, memory and false starts on a 1.75C.
- **Hermes:** map a second voice provider onto the command and event boundary, including cancellation and disconnection.
- **Visuals:** explore alternative animated faces and an animated orb. Feed measured playback or microphone levels into audio-reactive expressions. Live desktop voice uses measured playback levels. The offline simulator and ESP32 still use synthetic movement.
- **Remote connectivity:** evaluate latency, security, memory and routing for remote access, including whether Tailscale belongs on a gateway rather than the device.
- **Battery operation:** measure actual current per state, validate the PMIC and investigate standby, deep sleep and wake sources.
- **More targets:** isolate any new display, codec and power mappings in their own board packages after the first board is stable.

These are research directions, not enabled features.
