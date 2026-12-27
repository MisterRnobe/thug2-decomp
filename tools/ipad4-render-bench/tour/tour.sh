#!/bin/bash
set -euo pipefail
d=$1; shift
app=/Applications/THUG2.app
dev(){ ssh -n -F "$IOS_CONFIG" ios-target "$@"; }
copy(){ scp -q -F "$IOS_CONFIG" "$@"; }
sleep 2
dev 'set -e; uname -m; id -un; test "$(uname -m)" = iPad3,6; test "$(id -un)" = root; if ps ax | grep -Ei "[F]latout|/[F]O2|[/]Applications/THUG2.app/"; then exit 1; fi'
dev "cd $app; test ! -e NO.cube && test ! -e city.route && test ! -L city.route && test ! -e tour.map && test ! -L tour.map && test -x THUG2"
stage=$(dev 'mktemp -d /var/mobile/Media/THUG2-ipad4/atlas.XXXXXX')
[[ $stage =~ ^/var/mobile/Media/THUG2-ipad4/atlas\.[A-Za-z0-9]+$ ]]
echo "$stage" >"$d/stage"
echo "$stage"
(cd "$d" && shasum -a 256 THUG2 >checks)
copy "$d"/{THUG2,checks} out/ipad4/launch "ios-target:$stage/"
dev "set -e; cd $stage; sha256sum -c checks; chmod 755 . launch THUG2; cp -p $app/THUG2 original; cmp $app/THUG2 original"
stop="if ps ax | grep -q '[/]Applications/THUG2.app/THUG2'; then killall -9 THUG2; sleep 2; fi"
cleanup(){
 dev "set -e; cd $app; $stop; cp -p $stage/original .tour-return; mv .tour-return THUG2; cmp THUG2 $stage/original; for file in tour.map city.route; do if test -L \$file && test \"\$(readlink \$file)\" = \"$stage/\$file\"; then unlink \$file; fi; done; echo restored; cd $stage; rm -f THUG2 tour.map city.route checks original launch; cd ..; rmdir $stage"
}
trap cleanup EXIT
dev "set -e; cd $app; ln -s $stage/city.route .; ln -s $stage/tour.map .; cp -p $stage/THUG2 .tour-next; mv .tour-next THUG2; cmp THUG2 $stage/THUG2"
for city in "$@"; do
 [[ $city =~ ^[A-Z]{2}2?$ ]]
 test ! -s "$d/$city.log" || continue
 n=$(awk 'END {print NR-1}' "$d/$city.route")
 echo "start $city $n"
 copy "$d/$city.route" "ios-target:$stage/city.route"
 if [[ $d == */run ]]; then copy "$d/$city.map" "ios-target:$stage/tour.map"; fi
 dev "$stage/launch"
 sleep 5
 log=$(dev 'ls -t /var/mobile/Containers/Data/Application/*/tmp/thug2-triple.log /tmp/thug2-triple.log /var/mobile/tmp/thug2-triple.log 2>/dev/null |head -1')
 [[ $log == */thug2-triple.log ]]
 for ((i=0;i<100;i++)); do
  if ! status=$(dev "grep -E '^tour (load|leg|done)' '$log'|tail -1; ps ax|grep '[/]Applications/THUG2.app/THUG2'|cut -c1-100"); then sleep 4; continue; fi
  if grep -q "tour done $city $n" <<<"$status"; then break; fi
  if ! grep -q 'THUG2.app' <<<"$status"; then break; fi
  sleep 3
 done
 copy "ios-target:$log" "$d/$city.tmp"
 grep "^tour done $city $n" "$d/$city.tmp"
 mv "$d/$city.tmp" "$d/$city.log"
 dev "$stop"
done
