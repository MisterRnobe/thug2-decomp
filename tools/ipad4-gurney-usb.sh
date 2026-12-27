#!/bin/bash
# Keep the USB lock through restore and log collection.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ${1:-} == --pi ]]; then
    shift
    exec tools/ipad4-lock --owner THUG2 -- bash tools/ipad4-gurney-usb.sh --locked --pi "$@"
fi
if [[ ${1:-} != --locked ]]; then
    exec tools/ipad4-lock --usb --owner THUG2-Gurney -- bash tools/ipad4-gurney-usb.sh --locked "$@"
fi
host=airmonitor-ipad
dir=out/ipad4/gurney
shift
opts=(-o BatchMode=yes -o ConnectTimeout=10)
pi=0
if [[ ${1:-} == --pi ]]; then
    shift
    pi=1
    opts+=(-o "ProxyCommand=ssh -W 127.0.0.1:2223 calories-pi")
fi
if [[ ${1:-} == --layers ]]; then dir="$dir-layers"; fi
if [[ ${1:-} == --cost ]]; then dir="$dir-cost"; fi
end=414
output=$dir/engine.log
case "${1:-}" in
    --flip|--flip-shots|--water-layers|--freeze|--replay|--water|--water-shots) city_route=1 ;;
    --raster|--sectors|--worldatlas|--statebatch|--geomcpu|--layercpu|--hud|--mist|--effect-test|--particles|--quarter|--rgb565|--ring|--control|--tickbase|--ticklate|--pvbase|--pvrtc|--entity-list|--entity-dense|--compiled|--matbase|--posbase|--pos16|--sizeprobe|--swapA|--swapB|--swapPixels)
        city_route=1 ;;
    *) city_route=0 ;;
esac
if (( city_route )); then
    case "$1-${2:-}" in --mist-DJ|--effect-test-SE|--flip-DJ|--flip-shots-DJ|--water-layers-DJ|--freeze-DJ|--replay-DJ|--water-DJ|--water-shots-DJ|*-BE|*-BA|*-BO) ;; *) echo "Expected BE, BA or BO" >&2; exit 2 ;; esac
    dir=out/ipad4/${1#--}-$2-profile
    output=out/ipad4/${1#--}-$2.log
    if [[ $1 == --control ]]; then output=out/ipad4/index-control-$2.log; fi
    end=390
    if [[ $1 == --raster || $1 == --sectors || $1 == --worldatlas || $1 == --statebatch || $1 == --geomcpu || $1 == --layercpu || $1 == --hud || $1 == --mist || ( $1 == --effect-test && $2 == SE ) ]]; then end=174; fi
fi
if [[ ${1:-} == --replay ]]; then
    dir=out/ipad4/freeze-DJ-profile
    slot=${3:-inside}
    case "$slot" in before|inside|after) ;; *) exit 2 ;; esac
    test -s "$dir/$slot.bin"
    output="$dir/$slot.log"
fi
bin=$dir/Payload/THUG2.app/THUG2
app=/Applications/THUG2.app
test -x "$bin"
device() { ssh "${opts[@]}" "$host" "$@"; }
vent=${3:-}
if [[ ${1:-} == --raster ]]; then
    [[ $2 == BO && $vent =~ ^([1-9]|10|11|12)$ ]] || exit 2
    dir="$dir/mode-$vent"
    mkdir -p "$dir"
    output=$dir/run.log
elif [[ ${1:-} == --mist && -n $vent ]]; then
    [[ ( $2 == BO && $vent =~ ^[1-9]$ ) || ( $2 == DJ && $vent =~ ^[89]$ ) ]] || exit 2
    dir=out/ipad4/vent-$vent
    if [[ $vent == 9 ]]; then dir=out/ipad4/aggregate-$2; fi
    if [[ $vent == 8 ]]; then dir=out/ipad4/fast-particles-$2; fi
    mkdir -p "$dir"
    output=$dir/run.log
else
    vent=
fi
input=
backup=
cleanup() {
    if [[ -n $input ]]; then device "rm -f $input" || true; fi
    if [[ -n $backup ]]; then
        device "set -e; cd $app; killall -9 THUG2 || true; sleep 2; cp -p $backup/original $backup/restoring; mv $backup/restoring THUG2; cmp $backup/original THUG2; rm $backup/original; rmdir $backup; echo restored" ||
            { echo "Restore failed, backup at $backup/original" >&2; exit 1; }
    fi
}
trap cleanup EXIT
if (( !pi )) && ! lsof -nP -iTCP:2223 -sTCP:LISTEN >/dev/null; then
    # Keep the shared proxy alive without inheriting the USB lock descriptor.
    python3 - "$dir/iproxy.log" <<'PROXY'
import subprocess, sys
with open(sys.argv[1], 'ab') as log:
    proxy = subprocess.Popen(['iproxy', '-s', '127.0.0.1', '2223:2223'],
                             stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                             close_fds=True, start_new_session=True)
    try:
        proxy.wait(timeout=1)
    except subprocess.TimeoutExpired:
        pass
    else:
        sys.exit('iproxy stopped during startup')
PROXY
fi
device 'test "$(sysctl -n hw.machine)" = iPad3,6 || exit 1; uname -a; test -x /var/tmp/launch && test -x /Applications/THUG2.app/THUG2'
if device 'ps ax | grep -Ei "[F]latout|/[F]O2|[/]Applications/THUG2.app/" >/dev/null'; then
    echo "Game still active, no changes" >&2
    exit 75
fi
log=$(device 'ls -t /var/mobile/Containers/Data/Application/*/tmp/thug2-engine.log | head -1')
[[ $log =~ ^/var/mobile/Containers/Data/Application/[0-9A-Fa-f-]+/tmp/thug2-engine.log$ ]]
if [[ ${1:-} == --freeze || ${1:-} == --replay ]]; then
    remote=${log%/*}/thug2-dj-input.bin
    device "test ! -e $remote"
    if [[ $1 == --replay ]]; then
        input=$remote
        scp -q "${opts[@]}" "$dir/$slot.bin" "$host:$input"
        device "cat $input" | cmp "$dir/$slot.bin" -
    fi
fi
if [[ -n $vent ]]; then
    remote=${log%/*}/thug2-vent-test
    device "set -C; echo $vent > $remote"
    input=$remote
fi
stage=$(device "mktemp -d $app/.gurney.XXXXXX")
[[ $stage =~ ^/Applications/THUG2\.app/\.gurney\.[A-Za-z0-9]+$ ]]
scp -q "${opts[@]}" "$bin" "$host:$stage/test"
device "cat $stage/test" | cmp "$bin" -
device "set -e; cd $app; chmod 755 $stage/test; cp -p THUG2 $stage/original; cmp THUG2 $stage/original"
backup=$stage
echo "Backup $backup/original"
device "set -e; mv $stage/test $app/THUG2; /var/tmp/launch local.thug2.ipad"
marker="^jump ${end}[0-9] "
if [[ ${1:-} == --freeze ]]; then marker="^snapshot recorded"; fi
if [[ ${1:-} == --replay ]]; then marker="^snapshot \(replayed\|failed\)"; fi
if [[ ${1:-} == --flip-shots ]]; then marker="^water flip 3 "; fi
if [[ ${1:-} == --water-shots ]]; then marker="^water density 3 "; fi
tries=65
# SGX can take hundreds of milliseconds per draw frame when sampler
# uniforms change between materials. Keep the full paired route.
if [[ $1 == --raster && ( $vent == 11 || $vent == 12 ) ]]; then tries=330; fi
if [[ ${1:-} == --effect-test ]]; then tries=95; fi
device "for i in \$(seq 1 $tries); do if test $log -nt $app/THUG2 && grep -q '$marker' $log; then break; fi; sleep 2; done"
scp -q "${opts[@]}" "$host:$log" "$output"
if [[ ${1:-} == --flip || ${1:-} == --flip-shots ]]; then
    grep -q '^spray atlas ready 1024x1024' "$output"
    grep -q '^retina60 2048 1536 1 60 ' "$output"
fi
if [[ ${1:-} == --freeze || ${1:-} == --replay ]]; then
    grep -q "$marker" "$output"
    if [[ $1 == --freeze ]]; then
        test "$(grep -c '^snapshot saved .* 1$' "$output")" = 3
        for slot in before inside after; do
            file=${log%/*}/thug2-dj-$slot.bin
            device "test $file -nt $app/THUG2"
            scp -q "${opts[@]}" "$host:$file" "$dir/$slot.bin"
        done
    fi
    cleanup
    trap - EXIT
    if [[ $1 == --replay ]]; then
        python3 tools/ipad4-snapshot.py "$dir/$slot.bin" --log "$output"
    fi
    grep -E '^snapshot (saved|load|recorded|replayed)' "$output"
    exit 0
elif [[ ${1:-} == --raster || ${1:-} == --sectors || ${1:-} == --worldatlas || ${1:-} == --statebatch || ${1:-} == --geomcpu || ${1:-} == --layercpu || ${1:-} == --hud || ${1:-} == --effect-test || ${1:-} == --mist ]]; then
    shots=2
    if [[ $2 != BO || $1 == --mist || $1 == --raster || $1 == --sectors || $1 == --worldatlas || $1 == --statebatch || $1 == --geomcpu || $1 == --layercpu || $1 == --hud ]]; then shots=4; fi
    for ((n=0; n<shots; ++n)); do
        shot=${log%/*}/thug2-effect-$n.ppm
        device "test $shot -nt $app/THUG2"
        scp -q "${opts[@]}" "$host:$shot" "$dir/$n.ppm"
    done
elif [[ ${1:-} == --water-shots || ${1:-} == --flip-shots ]]; then
    for n in 0 6 12; do
        shot=${log%/*}/thug2-water-$n.ppm
        device "test $shot -nt $app/THUG2"
        scp -q "${opts[@]}" "$host:$shot" "$dir/$n.ppm"
    done
elif [[ ${1:-} == --particles || ${1:-} == --water-layers || ${1:-} == --water || ${1:-} == --posbase || ${1:-} == --pos16 ]]; then
    shot=${log%/*}/thug2-limited.ppm
    if device "test $shot -nt $app/THUG2"; then
        scp -q "${opts[@]}" "$host:$shot" "$dir/warmup.ppm"
    else
        echo "No fresh position capture" >&2
        exit 1
    fi
fi
if [[ ${1:-} == --layers ]]; then
    for mode in limited half quarter off; do
        shot=${log%/*}/thug2-$mode.ppm
        if device "test $shot -nt $app/THUG2"; then
            scp -q "${opts[@]}" "$host:$shot" "$dir/$mode.ppm"
        fi
    done
fi
cleanup
trap - EXIT
if [[ ${1:-} == --water-shots || ${1:-} == --flip-shots ]]; then
    exit 0
elif [[ ${1:-} == --flip || ${1:-} == --water-layers || ${1:-} == --water ]]; then
    python3 tools/ipad4-water.py "$output"
elif [[ ${1:-} == --raster ]]; then
    grep -q "^raster mode $vent$" "$output"
    python3 tools/ipad4-raster.py "$output"
elif [[ ${1:-} == --sectors ]]; then
    python3 tools/ipad4-hud.py "$output" --sectors
elif [[ ${1:-} == --worldatlas ]]; then
    python3 tools/ipad4-hud.py "$output" --worldatlas
elif [[ ${1:-} == --statebatch ]]; then
    python3 tools/ipad4-hud.py "$output" --statebatch
elif [[ ${1:-} == --geomcpu ]]; then
    python3 tools/ipad4-hud.py "$output" --geomcpu
elif [[ ${1:-} == --layercpu ]]; then
    python3 tools/ipad4-hud.py "$output" --layercpu
elif [[ ${1:-} == --hud ]]; then
    python3 tools/ipad4-hud.py "$output"
elif [[ ${1:-} == --effect-test || ${1:-} == --mist ]]; then
    if [[ -n $vent ]]; then grep -q "^vent test $vent$" "$output"; fi
    python3 tools/ipad4-effect-compare.py "$output"
elif [[ ${1:-} == --swapA || ${1:-} == --swapB || ${1:-} == --swapPixels ]]; then
    python3 tools/ipad4-swap.py "${1#--}" "$2"
elif (( city_route )); then
    python3 tools/ipad4-retina.py "$@"
else
    python3 tools/ipad4-gurney.py "$output" "$@"
fi
