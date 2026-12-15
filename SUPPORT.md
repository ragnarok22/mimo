# Getting help with Mimo

Start with the step where things went wrong:

| Problem | What to try |
| --- | --- |
| The build fails or the simulator won't open | Check the [development prerequisites and troubleshooting](docs/DEVELOPMENT.md). Run `make dev` to try the offline simulator. |
| The face works but desktop voice doesn't | Run `make voice-check` to check the Assist pipeline without opening the microphone. See [live desktop voice](docs/SIMULATOR.md#live-desktop-voice). |
| The phone can't join Mimo or Home Assistant can't find it | Follow the [QR setup troubleshooting steps](docs/SETUP.md#if-something-gets-in-the-way). |
| Flashing, touch, display or audio fails on the board | Check the [board identification and installation guide](docs/HARDWARE.md). The **1.75C** and **1.75** have different wiring. |

## Still stuck?

[Search issues](https://github.com/ragnarok22/mimo/issues) or [ask a question](https://github.com/ragnarok22/mimo/issues/new?labels=question). Include the command or action you tried, the first error and your Mimo revision (`git rev-parse --short HEAD`). Mention your OS or the exact board model and whether you used the personal or QR setup firmware.

Remove credentials, real setup QR codes and personal details from logs and screenshots. For a suspected vulnerability, follow the [security policy](SECURITY.md) instead.
