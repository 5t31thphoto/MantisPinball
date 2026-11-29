#!/bin/sh
# Build the PC harness (runs the real engine + tables headless).
cd "$(dirname "$0")/../.." || exit 1
g++ -std=gnu++17 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
  -o tools/host/pinhost tools/host/host.cpp src/engine/*.cpp src/tables/*.cpp -lm
