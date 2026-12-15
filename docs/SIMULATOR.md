# Desktop simulator

`make dev` compiles the ESPHome host target and opens a 466 × 466 SDL2 window. The slate corners are outside the active circle. Drag with the primary mouse button to emulate a finger. The simulator runs the same LVGL draw functions, gestures and state machine as the firmware.

| Input | Behavior |
| --- | --- |
| Click the idle face / Space | Start a simulated voice turn |
| Click during a turn / Space | Cancel listening, thinking or speech |
| Click while sleeping | Wake only |
| Drag left on the face | Open settings |
| Drag right off a slider track | Return to the face from either settings page |
| Tab / Escape | Toggle settings / return to the face |
| F12 | Save a BMP to `.esphome/snapshots/mimo-simulator/` |
| Close the window | Quit |

On some Mac keyboards use **Fn + F12**. A normal turn listens for 2.6 seconds, thinks for 1.8 seconds and speaks for 3.5 seconds. The mouth responds to a synthetic amplitude signal. The simulator neither records nor plays sound. Volume is stored for testing; brightness changes the on-screen preview.

## Expression shortcuts

| Key | Expression | Key | Expression | Key | Expression |
| --- | --- | --- | --- | --- | --- |
| 1 | Booting | 2 | Idle | 3 | Listening |
| 4 | Thinking | 5 | Speaking | 6 | Sleeping |
| 7 | Muted | 8 | Disconnected | 9 | Error |

The number row cancels the timed turn and previews the chosen state. Booting and error automatically settle. Use **2** to restore the idle preview. Previewing mute does not change the stored microphone setting. If you muted the microphone in settings, turn it on there to start a turn.

## Settings

- Tap or drag the volume, brightness or animation tracks. Brightness has a 10% minimum. Animation scales idle and speech movement.
- Tap the microphone button to toggle mute. Tap the moon to cycle through 30 seconds, 1 minute, 5 minutes, 15 minutes and never.
- Tap the connection row to view device and provider details. The desktop connection is simulated. Use the back chevron to go up one level.
- To swipe home, start on a label or at the edge of the circle. A drag beginning on a slider belongs to that slider.

ESPHome stores desktop preferences at `~/.esphome/prefs/mimo-simulator.prefs`. For an independent session, run `ESPHOME_PREFDIR="$PWD/.build/preview" make dev`. To restore defaults, close the simulator and move its `.prefs` file aside.
