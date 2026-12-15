# Development

## Environment

Use Apple Silicon macOS, the Xcode Command Line Tools, Git and Homebrew. Ensure `brew` is on `PATH` (normally `/opt/homebrew/bin`). From the checkout run:

```sh
make setup
make dev
```

`make setup` installs missing `uv` and `sdl2` commands, uses `uv.lock` with Python 3.12, and creates an ignored `secrets.yaml` only if absent. ESPHome 2026.11.3 uses a native C++20/Ninja host build and LVGL 9.6.0. The ESP-IDF toolchain downloads on the first firmware build. Allow several GB for its caches. Development does not require a global ESPHome installation.

On Linux install `build-essential`, `git`, `libsdl2-dev`, `pkg-config` and [uv](https://docs.astral.sh/uv/) first. A graphical desktop is required for `make dev`; `make smoke` uses SDL's dummy video driver. Intel macOS is excluded from the lock because this ESPHome release has conflicting `cryptography` requirements there.

## Edit and check

1. Edit the shared headers or YAML. Close the window and run `make dev` again for an incremental build.
2. Run `make format` to apply clang-format, `make lint` to check formatting, C++ syntax and ESPHome schemas, and `make test` for deterministic, framework-free tests.
3. For rendering, gestures or preferences, run `make smoke`. It builds `smoke.yaml`, which imports the simulator, injects SDL mouse events, exercises shortcuts and saves BMPs in `.build/smoke/`. A second process verifies that all five settings survive a restart. A third process exercises the first-boot screens, interruption, retry and reset. Test preferences are isolated from your simulator.
4. For desktop Assist, run `make test-voice`. It compiles the native smoke target and exercises it against a loopback WebSocket and HTTP server with miniaudio's null backend. No microphone, credentials or live Home Assistant are used. See [Live desktop voice](SIMULATOR.md#live-desktop-voice) for a manual test with real devices.
5. Run `make build` for changes affecting hardware or shared code. ESPHome creates `.esphome/build/mimo/build/firmware.factory.bin` and `firmware.ota.bin`. These contain local configuration; keep them private.
6. Run `make build-factory` to check the [QR setup profile](SETUP.md). Run `make dev-setup` to exercise its local web page and LVGL screens together.

GitHub Actions runs the headless SDL simulator, voice tests and firmware builds on Ubuntu 24.04. Personal builds use ephemeral credentials. The factory job runs without a secrets file. The workflow does not publish binaries. Keep `uv.lock` with dependency changes. After editing `pyproject.toml`, use `uv lock` then `make setup`.

## Troubleshooting

- **SDL not found:** check `sdl2-config --libs --cflags`, `which brew` and `uname -m`. Use native arm64 tools in the same shell.
- **Unexpected generated code:** run `make clean` and rebuild. This clears `.esphome/build` and `.build`, keeping the virtual environment, credentials, dependency caches and desktop preferences.
- **Configuration output:** `make lint` saves ESPHome's redacted output to `.build/config.log`. This ESPHome version can warn about its redaction heuristic for `snapshot_key` and `transparency_key`; these are display options. Hardware-specific warnings are explained in [Hardware](HARDWARE.md).
- **USB or OTA:** see [Hardware](HARDWARE.md) for port selection, key management and first-boot checks.
