# DPVControl Makefile
# Unified command interface for building and testing

# Detect platform
ifeq ($(OS),Windows_NT)
       PYTHON=python
       PIP=$(PYTHON) -m pip
       PIO=$(PYTHON) -m platformio
else
       # On Linux/macOS, use the venv if it exists
       VENV_DIR=.venv
       ifneq ($(wildcard $(VENV_DIR)/bin/python3),)
              PYTHON=$(VENV_DIR)/bin/python3
       else
              PYTHON=python3
       endif
       PIP=$(PYTHON) -m pip
       PIO=$(PYTHON) -m platformio
endif

.DEFAULT_GOAL := help

.PHONY: help install venv test build check clean upload monitor hook

help:
	@echo "DPVControl Makefile (Linux/macOS; full set of tasks: scripts/*.sh, on Windows scripts/*.ps1)"
	@echo "Available targets:"
	@echo "  install  - Install Python dependencies, PlatformIO, and pre-commit hook"
	@echo "  venv     - Create Python virtual environment (Linux/macOS)"
	@echo "  test     - Run unit tests"
	@echo "  build    - Build firmware"
	@echo "  check    - Run unit tests and build firmware"
	@echo "  upload   - Build and upload firmware to ESP32 via USB"
	@echo "  monitor  - Open serial monitor"
	@echo "  clean    - Remove build artifacts"
	@echo "  hook     - Install git pre-commit hook"

# Create venv (Linux/macOS only, no-op on Windows)
venv:
ifeq ($(OS),Windows_NT)
	@echo "Virtual environment not needed on Windows (use pip directly)."
else
	@if [ ! -d "$(VENV_DIR)" ]; then \
		echo "Creating virtual environment in $(VENV_DIR)..."; \
		python3 -m venv $(VENV_DIR); \
		echo "Virtual environment created. Run 'make install' next."; \
	else \
		echo "Virtual environment already exists."; \
	fi
endif

install: venv hook
	$(PIP) install --upgrade pip
	$(PIP) install --upgrade platformio requests

# Install git pre-commit hook that runs tests before each commit (same hook as scripts/install-hook.ps1)
hook:
	@if [ -d ".git" ]; then \
		mkdir -p .git/hooks; \
		cp scripts/hooks/pre-commit .git/hooks/pre-commit; \
		chmod +x .git/hooks/pre-commit; \
		echo "Pre-commit hook installed."; \
	else \
		echo "Not a git repository - skipping hook installation."; \
	fi

test:
	$(PIO) test -e native

build:
	$(PIO) run -e esp32dev

check: test build

upload: build
	$(PIO) run -e esp32dev -t nobuild -t upload

monitor:
	$(PIO) device monitor -e esp32dev -b 115200

clean:
	$(PIO) run -e esp32dev -t clean
