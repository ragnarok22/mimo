# Contributing to Mimo

Use `make setup` and `make dev` on Apple Silicon. See [Development](docs/DEVELOPMENT.md) for tool versions and [Architecture](docs/ARCHITECTURE.md) for the boundaries between providers, input and rendering.

- Keep changes focused. Use English, kebab-case filenames and PascalCase C++ classes except where frameworks require other names.
- Put behavior and procedural drawing in C++; use ESPHome YAML for wiring. Keep the desktop path independent of device components and online services.
- Use `make format`, `make lint` and `make test`. Add focused regression cases for state, gesture or persistence bugs. Run `make smoke` after UI changes and `make build` for shared or device changes.
- Include a simulator capture for visible changes. For hardware reports include the exact board suffix, revision, ESPHome version, relevant logs and what was tested on a real unit.
- Keep credentials, private logs, generated firmware and build trees local. Record attribution and license terms for new dependencies or adapted material.

In a pull request, briefly describe the user-visible change, why it is needed and the checks you ran. Distinguish simulated behavior from bench results.
