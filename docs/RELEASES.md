# Firmware releases

Each new tag pushed to GitHub builds all entries in [the board catalog](../boards/release.json). A release contains one merged USB image per board and profile plus `SHA256SUMS`. For example, tag `v1.2.3` produces the following files for the 1.75C.

| File | What to enter on the phone after scanning the QR code |
| --- | --- |
| `waveshare-175c-factory-v1.2.3.bin` | Wi-Fi. Pair in Home Assistant to establish an ESPHome key. This is the [browser installer](SETUP.md) profile. |
| `waveshare-175c-assist-v1.2.3.bin` | Wi-Fi and your own ESPHome encryption key. Enter that same key when adding the device in Home Assistant. |
| `waveshare-175c-hermes-v1.2.3.bin` | Wi-Fi, two HTTPS API bases ending in `/v1`, their bearer keys and the model ID. Follow [Hermes server setup](HERMES.md#configure-hermes) and install ffmpeg for PCM conversion. No Home Assistant pairing. |
| `waveshare-175c-tailscale-v1.2.3.bin` | Wi-Fi, an ESPHome encryption key and a single-use [Tailscale auth key](TAILSCALE.md#prepare-a-personal-device). Approve the node and add it in Home Assistant using its tailnet address. |

For the two profiles that ask for an ESPHome key, generate a unique 32-byte key per device with `openssl rand -base64 32` and keep a private copy. Configure only through the device's temporary WPA network. The local page uses HTTP. Treat the device and its stored credentials as private. Reset the unit and revoke its keys before transferring ownership.

## USB installation

1. Check the [board revision and flash size](HARDWARE.md#first-installation). The supported board is the **1.75C with 32 MB**, distinct from the 1.75.
2. Download the matching image and `SHA256SUMS` from the same release. Compare the downloaded file's SHA-256 digest with its line in the manifest.
3. For a **new or erased board**, write the merged image at offset zero with ESPTool. Replace the port, filename and version below. Back up settings before switching profiles. Erase the previous flash first when changing profiles to clear saved credentials and network identity. Erasing permanently removes all device settings.
4. Power-cycle, scan the QR code on Mimo and use the table above. A wrong Hermes key or unreachable service can leave the device waiting. Check time and server availability, then use **Start over** to reconfigure.

```sh
shasum -a 256 waveshare-175c-hermes-v1.2.3.bin
uv run --locked esptool --chip esp32s3 --port /dev/ttyACM0 write-flash 0x0 waveshare-175c-hermes-v1.2.3.bin
```

Public images are USB-only. For encrypted OTA or compile-time credentials, use the existing personal build targets locally. Never upload a personal binary to a release. Physical setup, audio, recovery and Tailscale enrollment are pending validation on the board.

## Maintainers

[The workflow](../.github/workflows/release.yaml) runs a packaging rehearsal on relevant pull requests. Only a newly created tag can publish. Tag updates and deletion skip the release. The publishing job verifies the original commit and checksums. Only this job has write permission. A partial, duplicated or mismatched set fails verification. Normal version tags keep their spelling, including a leading `v`. A tag containing a slash or other unsafe filename characters gets a sanitized filename with a short hash. The release retains the original tag.

To support another board, add its hardware package, public YAML entry points and a catalog entry. Each profile maps to its YAML path and ESPHome project name. Specify the ESP image chip ID, flash capacity in MiB and application offset in bytes. Reuse the QR module and voice adapters. The matrix expands from the catalog, so a board can support a subset of profiles. A different binary format will also need a validator in [the packaging script](../scripts/firmware-release.py).

To rehearse locally from a clean checkout, run `python3 scripts/firmware-release.py plan -- v1.2.3`, compile each listed configuration with `uv run --locked esphome compile`, then run `python3 scripts/firmware-release.py stage --file FILENAME -- v1.2.3` per entry. Finish with `python3 scripts/firmware-release.py collect -- v1.2.3` in the same checkout. Only files in `.build/release/` are staged.
