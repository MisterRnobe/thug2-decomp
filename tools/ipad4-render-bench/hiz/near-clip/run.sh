#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
dev(){ ssh -n -F "$IOS_CONFIG" ios-target "$@"; }
dev 'uname -m; id -un; test "$(uname -m)" = iPad3,6 && test "$(id -un)" = root'
stage=$(dev 'mktemp -d /var/tmp/thug-hiz.XXXXXX')
[[ "$stage" =~ ^/var/tmp/thug-hiz\.[A-Za-z0-9]+$ ]]
echo "$stage" >stage
shasum -a 256 hiz *.bin > checks
scp -q -F "$IOS_CONFIG" hiz checks *.bin "ios-target:$stage/"
dev "cd $stage && sha256sum -c checks >/dev/null && chmod 755 hiz && ./hiz *.bin >result.csv && wc -l result.csv"
scp -q -F "$IOS_CONFIG" "ios-target:$stage/result.csv" result.csv
dev "cd $stage && ./hiz restart_swamp.bin restart_natchez.bin restart_church.bin CTF_Restart_Yellow.bin >repeat.csv"
scp -q -F "$IOS_CONFIG" "ios-target:$stage/repeat.csv" repeat.csv
dev "cd $stage && rm -f -- hiz checks *.bin result.csv repeat.csv && cd /var/tmp && rmdir $stage"
