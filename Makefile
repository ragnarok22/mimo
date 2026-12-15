ESPHOME := uv run --locked esphome
FORMAT := uv run --locked clang-format
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -Icomponents -Isimulator
SOURCES := $(wildcard components/mimo/*.h simulator/*.h tests/*.cpp tests/*.h)
PORT ?= $(firstword $(wildcard /dev/cu.usbmodem* /dev/ttyACM*))
HOST ?= mimo.local

.PHONY: setup dev dev-voice voice-check test-voice simulator build flash ota logs test smoke lint format clean

setup:
	@command -v uv >/dev/null || brew install uv
	@command -v sdl2-config >/dev/null || brew install sdl2
	uv sync --locked
	@uv run --locked python scripts/init-secrets.py

dev:
	$(ESPHOME) run simulator.yaml

dev-voice: simulator
	uv run --locked --group voice python -m voice .esphome/build/mimo-simulator/.pioenvs/mimo-simulator/program

voice-check:
	uv run --locked --group voice python -m voice --check

test-voice:
	$(ESPHOME) compile smoke.yaml
	uv run --locked --group voice python -m unittest discover -s tests -p 'test_voice*.py' -v

simulator:
	$(ESPHOME) compile simulator.yaml

build:
	$(ESPHOME) compile device.yaml

flash: build
	@test -n "$(PORT)" || (echo "Connect USB or set PORT=/dev/cu.usbmodem…"; exit 1)
	$(ESPHOME) upload device.yaml --device "$(PORT)"

ota: build
	$(ESPHOME) upload device.yaml --device "$(HOST)"

logs:
	$(ESPHOME) logs device.yaml --device "$(or $(PORT),$(HOST))"

test:
	@mkdir -p .build
	$(CXX) $(CXXFLAGS) tests/mimo-test.cpp -o .build/mimo-test
	.build/mimo-test

smoke: export SDL_VIDEODRIVER := dummy
smoke: export ESPHOME_PREFDIR := $(CURDIR)/.build/smoke
smoke: export ESPHOME_SNAPSHOT_DIR := $(CURDIR)/.build/smoke
smoke:
	rm -rf .build/smoke
	$(ESPHOME) run smoke.yaml
	MIMO_VERIFY_SETTINGS=1 .esphome/build/mimo-check/.pioenvs/mimo-check/program

lint:
	$(FORMAT) --dry-run --Werror $(SOURCES)
	$(CXX) $(CXXFLAGS) -fsyntax-only tests/mimo-test.cpp
	@mkdir -p .build
	$(ESPHOME) config simulator.yaml device.yaml >.build/config.log || (cat .build/config.log; exit 1)

format:
	$(FORMAT) -i $(SOURCES)

clean:
	rm -rf .build .esphome/build
