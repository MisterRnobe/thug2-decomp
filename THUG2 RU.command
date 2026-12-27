#!/bin/sh
set -eu
cd "$(dirname "$0")"
dir="$PWD/out/build/macos-arm64"
export THUG2_UI_LANGUAGE=ru
export THUG2_UI_PACK="$dir/ru-preview/ui.ru.pack"
export THUG2_VOICE_DIR="$dir/ru-preview"
exec "$dir/thug2-decomp" "$@"
