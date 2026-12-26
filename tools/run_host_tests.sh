#!/bin/bash
# Host-side unit tests for the pure-math parts (no Arduino needed).
set -e
cd "$(dirname "$0")/.."
mkdir -p /tmp/sonora-tests
g++ -std=c++17 -O1 -Wall -o /tmp/sonora-tests/dsp test/host/test_dsp.cpp src/dsp.cpp -lm
/tmp/sonora-tests/dsp
g++ -std=c++17 -O1 -Wall -o /tmp/sonora-tests/skin test/host/test_skin_math.cpp -lm
/tmp/sonora-tests/skin
