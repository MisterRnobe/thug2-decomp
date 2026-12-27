#!/bin/zsh
set -eu
cd -- "${0:A:h}"
exec /usr/bin/open "out/build/macos-arm64/THUG2 Launcher.app"
