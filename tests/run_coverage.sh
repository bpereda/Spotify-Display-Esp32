#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$project_root"
mkdir -p build/tests build/coverage
# Clear previous counters so repeated runs report only this execution.
rm -f build/tests/*.gcda

"${CXX:-g++}" -std=c++11 -Wall -Wextra -pedantic --coverage -O0 -g \
  tests/playback_state_test.cpp -o build/tests/playback_state_test
build/tests/playback_state_test

"${PYTHON:-python3}" -m gcovr \
  --root . \
  --filter 'PlaybackState\.h$' \
  --object-directory build/tests \
  --gcov-executable "${GCOV:-gcov}" \
  --html-details build/coverage/index.html \
  --xml-pretty --xml build/coverage/coverage.xml \
  --markdown-summary build/coverage/summary.md \
  --print-summary \
  --fail-under-line 100 \
  --fail-under-branch 100
