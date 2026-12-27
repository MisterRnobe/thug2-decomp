#!/bin/bash
# Keep each map's diagnostic binary and IPA before the next build replaces them.
set -euo pipefail
cd "$(dirname "$0")/.."
for level in BO BE BA; do
    tools/build-ipad4.sh --layers "$level"
    cp out/ipad4/Payload/THUG2.app/THUG2 "out/ipad4/layers-$level"
    cp out/ipad4/THUG2.ipa "out/ipad4/layers-$level.ipa"
done
