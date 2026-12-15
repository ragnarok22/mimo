# Contributing to Mimo

You can help by improving the guides, reproducing a bug in the simulator or working through the [hardware checks](docs/HARDWARE.md#physical-checks-still-required) on a real 1.75C. Please follow the [code of conduct](CODE_OF_CONDUCT.md).

## Before you start

- For setup questions, see [Support](SUPPORT.md). Report vulnerabilities [privately](SECURITY.md).
- For bugs, [search existing issues](https://github.com/ragnarok22/mimo/issues) first. If you [open a report](https://github.com/ragnarok22/mimo/issues/new/choose), include the shortest steps that reproduce the problem, what you expected and what happened.
- For a new feature or board, check the [roadmap](docs/ROADMAP.md) and discuss the use case in an issue before starting a large change. Small fixes can go straight to a pull request.

## Make a change

[Fork Mimo](https://github.com/ragnarok22/mimo/fork), clone your fork and create a branch from `main`. Follow [Development](docs/DEVELOPMENT.md) for macOS or Linux prerequisites, then run:

```sh
make setup
make dev
```

The offline simulator needs no board, microphone or Home Assistant. Try the [simulator controls](docs/SIMULATOR.md) to reproduce the behavior before editing.

- Use English, kebab-case filenames and PascalCase C++ classes except where frameworks require other names.
- Keep shared behavior and drawing in `components/mimo/` and hardware wiring in ESPHome YAML. Keep the offline simulator independent of device components and online services. See [Architecture](docs/ARCHITECTURE.md) for how the pieces fit together.
- Edit source files rather than generated files under `.esphome/`. Include `uv.lock` with dependency changes.

## Check your work

For code changes, run `make lint` and `make test`. Use `make format` to format C++. Add a focused regression case for bugs in state transitions, gestures or persistence.

| If you changed… | Also run |
| --- | --- |
| Rendering, input or saved settings | `make smoke` |
| Desktop Assist | `make test-voice` (uses virtual audio and a local server) |
| Shared or device code | `make build` and `make build-factory` |
| First boot or the phone page | `make dev-setup` and `make build-factory` |

For documentation-only changes, check the affected instructions and links.

## Open a pull request

Push your branch to your fork and open a pull request against `ragnarok22/mimo:main`. Describe what changed and why, link any related issue and list the checks you ran. Distinguish simulator results, successful builds and tests on a real board. For hardware results include the exact board suffix, revision and ESPHome version.

For visible changes, include a simulator capture (**F12**). Use `make dev-setup` for screenshots with demo credentials. Keep real setup QR codes, tokens, `secrets.yaml`, `voice.local.toml`, private logs and firmware binaries out of commits and attachments.

By submitting original work, you agree to license it under Mimo's [MIT license](LICENSE). For new dependencies or adapted material, record the source, attribution and license terms in [third-party notices](THIRD_PARTY_NOTICES.md).
