#!/bin/bash
# Keep matched demand-loaded and prewarmed diagnostics for each map.
set -euo pipefail
cd "$(dirname "$0")/.."
for mode in shaders warm-shaders; do
    prefix=shader
    if [[ "$mode" == warm-shaders ]]; then prefix=warm; fi
    for level in BE BO BA; do
        tools/build-ipad4.sh "--$mode" "$level"
        cp out/ipad4/Payload/THUG2.app/THUG2 "out/ipad4/$prefix-$level"
        cp out/ipad4/THUG2.ipa "out/ipad4/$prefix-$level.ipa"
    done
done
