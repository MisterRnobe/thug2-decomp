#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
for level in ${1:-BO BA BE}; do
    case "$level" in BO|BA|BE) ;; *) exit 2 ;; esac
    for mode in ${2:-A B C D E}; do
        case "$mode" in A|B|C|D|E) ;; *) exit 2 ;; esac
        IPAD_ISOLATE="$mode" IPAD_GPU_SKIN=ON IPAD_RETINA_PROFILE=ON tools/build-ipad4.sh --frame-profile "$level"
    done
done
