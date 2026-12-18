#!/bin/sh
# Builds vr_track.cpp with the Arduino stand-in here and runs its host tests.
set -e
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/vr_track_test"
g++ -std=c++17 -O1 -Wall -Wextra -I. -o "$out" test_vr_track.cpp ../src/vr_track.cpp
"$out"
