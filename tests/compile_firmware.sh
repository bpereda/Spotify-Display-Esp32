#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
staging_dir="$project_root/build/firmware/SpotifyClean"
mkdir -p "$staging_dir"

# Arduino requires the sketch directory to match its primary .ino filename.
# Stage only firmware sources, using placeholder credentials even for local builds.
for source in "$project_root"/*.h "$project_root"/*.cpp "$project_root"/*.ino; do
  if [[ "$(basename "$source")" == "Secrets.h" ]]; then
    continue
  fi
  cp "$source" "$staging_dir/"
done
cp "$project_root/Secrets.example.h" "$staging_dir/Secrets.h"

"${ARDUINO_CLI:-arduino-cli}" compile \
  --fqbn esp32:esp32:esp32 \
  --build-path "$project_root/build/esp32" \
  "$staging_dir"
