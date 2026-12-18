ESPHOME := uv run --locked esphome
FORMAT := uv run --locked clang-format
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -Icomponents -Isimulator
LOGIC_TESTS := $(wildcard tests/*-test.cpp)
SOURCES := $(wildcard factory/components/captive_portal/*.cpp factory/components/captive_portal/*.h \
                      firmware/components/mimo_hermes/*.cpp firmware/components/mimo_hermes/*.h \
                      components/mimo/*.h simulator/*.h tests/*.h tests/smoke/*.h tests/firmware/*.cpp) $(LOGIC_TESTS)
PORT ?= $(firstword $(wildcard /dev/cu.usbmodem* /dev/ttyACM*))
HOST ?= mimo.local

.PHONY: setup dev dev-setup dev-voice dev-live dev-onboard dev-hermes voice-check test-voice test-hermes simulator build build-factory build-hermes flash-hermes ota-hermes build-tailscale flash-factory flash flash-tailscale ota ota-tailscale logs test smoke lint format clean help

setup: ## Install development dependencies and initialize local secrets
	@command -v uv >/dev/null || brew install uv
	@command -v sdl2-config >/dev/null || brew install sdl2
	uv sync --locked
	@uv run --locked python scripts/init-secrets.py

dev: ## Build and run the offline simulator
	$(ESPHOME) run simulator.yaml

dev-setup: simulator ## Preview first boot and the mobile page with sample data
	uv run --locked python scripts/preview-setup.py .esphome/build/mimo-simulator/.pioenvs/mimo-simulator/program

dev-voice: simulator ## Run the simulator with a microphone and Home Assistant Assist
	uv run --locked --group voice python -m voice .esphome/build/mimo-simulator/.pioenvs/mimo-simulator/program

dev-onboard: simulator ## Choose and connect a real voice profile after network setup
	uv run --locked --group voice python -m voice --onboard .esphome/build/mimo-simulator/.pioenvs/mimo-simulator/program

dev-live: simulator ## Select a configured voice provider in Settings
	uv run --locked --group voice python -m voice --live .esphome/build/mimo-simulator/.pioenvs/mimo-simulator/program

dev-hermes: simulator ## Run desktop voice with Hermes STT, agent and TTS
	uv run --locked --group voice python -m voice --hermes .esphome/build/mimo-simulator/.pioenvs/mimo-simulator/program

voice-check: ## List Assist pipelines and voice services without using the microphone
	uv run --locked --group voice python -m voice --check

test-voice: ## Test desktop voice providers with local servers and virtual audio devices
	@mkdir -p .build
	$(ESPHOME) compile smoke.yaml
	uv run --locked --group voice python -m unittest discover -s tests -p 'test_voice*.py' -v

simulator: ## Compile the simulator without launching it
	$(ESPHOME) compile simulator.yaml

build: ## Build personal firmware with local credentials and OTA
	$(ESPHOME) compile device.yaml

build-factory: ## Build the universal QR setup image without local secrets
	$(ESPHOME) compile factory.yaml

build-hermes: ## Build the personal Hermes voice profile
	$(ESPHOME) compile hermes.yaml

test-hermes: ## Test the ESP32 protocol with the ArduinoJson headers from build-hermes
	@mkdir -p .build
	$(CXX) $(CXXFLAGS) -isystem .esphome/build/mimo-hermes/managed_components/bblanchon__arduinojson/src tests/firmware/hermes-protocol.cpp -o .build/hermes-protocol
	.build/hermes-protocol

flash-hermes: build-hermes ## Install the Hermes profile over USB (PORT=...)
	@test -n "$(PORT)" || (echo "Connect USB or set PORT=/dev/cu.usbmodem…"; exit 1)
	$(ESPHOME) upload hermes.yaml --device "$(PORT)"

ota-hermes: HOST = mimo-hermes.local
ota-hermes: build-hermes ## Update the Hermes profile over Wi-Fi (HOST=...)
	$(ESPHOME) upload hermes.yaml --device "$(HOST)"

build-tailscale: ## Build the optional personal Tailscale profile
	$(ESPHOME) compile tailscale.yaml

flash-tailscale: build-tailscale ## Install the Tailscale profile over USB (PORT=...)
	@test -n "$(PORT)" || (echo "Connect USB or set PORT=/dev/cu.usbmodem…"; exit 1)
	$(ESPHOME) upload tailscale.yaml --device "$(PORT)"

ota-tailscale: HOST = mimo-vpn.local
ota-tailscale: build-tailscale ## Update the Tailscale profile over Wi-Fi (HOST=...)
	$(ESPHOME) upload tailscale.yaml --device "$(HOST)"

flash-factory: build-factory ## Flash the QR setup image over USB (PORT=...)
	@test -n "$(PORT)" || (echo "Connect USB or set PORT=/dev/cu.usbmodem…"; exit 1)
	$(ESPHOME) upload factory.yaml --device "$(PORT)"

flash: build ## Build and flash over USB (PORT=...)
	@test -n "$(PORT)" || (echo "Connect USB or set PORT=/dev/cu.usbmodem…"; exit 1)
	$(ESPHOME) upload device.yaml --device "$(PORT)"

ota: build ## Build and update over Wi-Fi (HOST=...)
	$(ESPHOME) upload device.yaml --device "$(HOST)"

logs: ## Open USB or network logs (PORT takes precedence over HOST)
	$(ESPHOME) logs device.yaml --device "$(or $(PORT),$(HOST))"

test: ## Run C++ logic and state transition tests
	@mkdir -p .build
	@set -e; for source in $(LOGIC_TESTS); do \
		program=".build/$$(basename "$$source" .cpp)"; \
		$(CXX) $(CXXFLAGS) "$$source" -o "$$program"; \
		"$$program"; \
	done

smoke: export SDL_VIDEODRIVER := dummy
smoke: export ESPHOME_PREFDIR := $(CURDIR)/.build/smoke
smoke: export ESPHOME_SNAPSHOT_DIR := $(CURDIR)/.build/smoke
smoke: ## Check simulator input, rendering and settings persistence
	rm -rf .build/smoke .build/setup .build/setup-es
	$(ESPHOME) run smoke.yaml
	MIMO_VERIFY_SETTINGS=1 .esphome/build/mimo-check/.pioenvs/mimo-check/program
	MIMO_SETUP=1 ESPHOME_PREFDIR="$(CURDIR)/.build/setup" .esphome/build/mimo-check/.pioenvs/mimo-check/program
	MIMO_SETUP=1 MIMO_TEST_ES=1 ESPHOME_PREFDIR="$(CURDIR)/.build/setup-es" .esphome/build/mimo-check/.pioenvs/mimo-check/program

lint: ## Check formatting, C++ syntax and ESPHome configurations
	$(FORMAT) --dry-run --Werror $(SOURCES)
	$(CXX) $(CXXFLAGS) -fsyntax-only $(LOGIC_TESTS)
	@mkdir -p .build
	$(ESPHOME) config simulator.yaml device.yaml factory.yaml >.build/config.log || (cat .build/config.log; exit 1)

format: ## Format C++ sources with clang-format
	$(FORMAT) -i $(SOURCES)

clean: ## Remove build outputs
	rm -rf .build .esphome/build

help: ## Show this help
	@printf 'Usage: make <target> [PORT=...] [HOST=...]\n\n'
	@awk -F ':.*## ' '/^[a-z-]+:.*## / {printf "  %-14s %s\n", $$1, $$2}' $(MAKEFILE_LIST)
	@printf '\nExamples:\n  make flash PORT=/dev/cu.usbmodem101\n  make logs PORT= HOST=mimo.local\n'
