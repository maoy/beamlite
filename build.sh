#!/bin/bash
# Build BeamLite natively on macOS (Apple Silicon or Intel).
# Needs: Xcode Command Line Tools (xcode-select --install).
# Uses Homebrew raylib if installed, otherwise builds raylib 5.5 from source once. (See Makefile.)
set -e
cd "$(dirname "$0")"
make -j"$(sysctl -n hw.ncpu)"
echo ">> Built ./beamlite  — run:  ./beamlite"
