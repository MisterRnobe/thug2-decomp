#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
# --diagnostic [level x,y,z,heading] starts a repeatable free-skate run.
# Keep other diagnostics isolated from the default layered geometry path.
gurney=OFF
gurney_layers=OFF
gurney_cost=OFF
if [[ ${1:-} == --gurney-cost ]]; then
    gurney_cost=ON
    shift
    set -- --gurney-layers "$@"
fi
if [[ ${1:-} == --gurney-layers ]]; then
    gurney_layers=ON
    shift
    set -- --gurney "$@"
fi
if [[ ${1:-} == --gurney ]]; then
    [[ $# == 1 ]] || { echo "Usage: $0 --gurney" >&2; exit 2; }
    gurney=ON
    # Match the optimizations of the normal frame-profile route.
    set -- --frame-profile BO
    IPAD_GPU_SKIN=ON
fi
skin_order=off
# Keep the historical baseline for unrelated A/B experiments.
compact_skin=OFF
direct_rig=OFF
staging_trace=OFF
release_vertices=OFF
world_uniforms=OFF
case "${1:-}" in
    ""|--frame-profile) world_uniforms=ON ;;
esac
case "${1:-}" in
    --staging) staging_trace=ON ;;
    ""|--frame-profile|--barcelona|--diagnostic|--native-only|--gpu-profile) release_vertices=ON ;;
esac
case "${1:-}" in
    ""|--frame-profile|--staging|--barcelona|--diagnostic|--native-only|--gpu-profile) compact_skin=ON; direct_rig=ON ;;
esac
particle_order=off
discard_order=off
mip_order=off
level_buffers=OFF
case "${1:-}" in
    ""|--frame-profile|--staging|--skin-forward|--skin-reverse|--particle-forward|--particle-reverse|--discard-forward|--discard-reverse|--mip-forward|--mip-reverse|--barcelona|--diagnostic|--native-only|--gpu-profile) level_buffers=${IPAD_LEVEL_BUFFERS:-ON} ;;
esac
texture_mode=off
prewarm=OFF
shader_trace=OFF
layer_compare=OFF
combined_order=OFF
resident_compare=OFF
static_compare=OFF
batch_compare=OFF
stream_compare=OFF
algorithm_audit=OFF
world_profile=OFF
world_light=OFF
level_compare=OFF
simulation_compare=OFF
visibility_compare=OFF
object_compare=OFF
cache_compare=OFF
stages=OFF
noop=OFF
overlay_gl=OFF
overlay_compare=OFF
wait_compare=OFF
wait_trace=OFF
city=OFF
compare=OFF
gpu_profile=OFF
native=OFF
level=
spot=
case "${1:-}" in
    --staging|--skin-forward|--skin-reverse|--particle-forward|--particle-reverse|--discard-forward|--discard-reverse|--mip-forward|--mip-reverse|--audit|--world-light|--frame-profile|--world-profile|--combined-forward|--combined-reverse|--resident|--static-batch|--batch|--level-fast|--simulation|--visibility|--objects|--textures|--layers|--shaders|--warm-shaders)
        city=ON
        if [[ "$1" == --textures ]]; then
            [[ $# == 3 && "$3" =~ ^(scalar|neon|preload)$ ]] || { echo "Usage: $0 --textures BA|BE|BO scalar|neon|preload" >&2; exit 2; }
            texture_mode=$3
        else
            [[ $# == 2 ]] || { echo "Usage: $0 $1 BA|BO|BE" >&2; exit 2; }
            if [[ "$1" == --skin-* ]]; then skin_order=${1#--skin-}
            elif [[ "$1" == --particle-* ]]; then particle_order=${1#--particle-}
            elif [[ "$1" == --discard-* ]]; then discard_order=${1#--discard-}
            elif [[ "$1" == --mip-* ]]; then mip_order=${1#--mip-}
            elif [[ "$1" == --audit ]]; then algorithm_audit=ON; world_profile=ON; world_light=ON
            elif [[ "$1" == --world-light ]]; then world_profile=ON; world_light=ON
            elif [[ "$1" == --world-profile || "$1" == --frame-profile ]]; then world_profile=ON
            elif [[ "$1" == --combined-* ]]; then
                batch_compare=ON; static_compare=ON; resident_compare=ON
                combined_order=${1#--combined-}
            elif [[ "$1" == --resident ]]; then batch_compare=ON; static_compare=ON; resident_compare=ON
            elif [[ "$1" == --static-batch ]]; then batch_compare=ON; static_compare=ON
            elif [[ "$1" == --batch ]]; then batch_compare=ON
            elif [[ "$1" == --level-fast ]]; then level_compare=ON
            elif [[ "$1" == --simulation ]]; then simulation_compare=ON
            elif [[ "$1" == --visibility ]]; then visibility_compare=ON
            elif [[ "$1" == --objects ]]; then object_compare=ON
            elif [[ "$1" == --layers ]]; then layer_compare=ON
            elif [[ "$1" != --staging ]]; then shader_trace=ON; fi
            if [[ "$1" == --warm-shaders ]]; then prewarm=ON; fi
        fi
        level="$2"
        case "$level" in
            BA) spot=1991.9,10.9,-1711.3,0 ;;
            BO) spot=2099,14,752,-90 ;;
            DJ)
                [[ "$1" == --frame-profile ]] || exit 2
                spot=-629,-1260,2848,180
                if [[ ${IPAD_WATER_SHOTS:-OFF} != ON || ${IPAD_FLIP_COMPARE:-OFF} == ON ]]; then
                    IPAD_RETINA_PROFILE=ON
                    if [[ ${IPAD_MIST_COMPARE:-OFF} != ON ]]; then IPAD_RETINA_LIMIT_RANGE=ON; fi
                fi
                ;;
            SE) [[ "$1" == --frame-profile && ${IPAD_EFFECT_COMPARE:-OFF} == ON ]] || exit 2
                spot=-181,-2157,7686,180 ;;
            BE) spot=27,125,-1806,-75 ;;
            *) echo "Unknown route: $level" >&2; exit 2 ;;
        esac
        ;;
    --barcelona|--barcelona-batch|--barcelona-stream|--barcelona-cache|--barcelona-stages|--barcelona-noop|--barcelona-overlay-gl|--barcelona-overlay|--barcelona-ab|--barcelona-waits|--barcelona-waits-ab)
        if [[ "$1" == --barcelona-batch ]]; then batch_compare=ON; fi
        if [[ "$1" == --barcelona-stream ]]; then stream_compare=ON; fi
        if [[ "$1" == --barcelona-cache ]]; then cache_compare=ON; fi
        if [[ "$1" == --barcelona-stages ]]; then stages=ON; noop=ON; fi
        if [[ "$1" == --barcelona-noop ]]; then noop=ON; fi
        if [[ "$1" == --barcelona-overlay-gl ]]; then overlay_compare=ON; overlay_gl=ON; fi
        if [[ "$1" == --barcelona-overlay ]]; then overlay_compare=ON; fi
        if [[ "$1" == --barcelona-waits-ab ]]; then wait_trace=ON; wait_compare=ON; fi
        if [[ "$1" == --barcelona-waits ]]; then wait_trace=ON; fi
        if [[ "$1" == --barcelona-ab ]]; then compare=ON; fi
        [[ $# == 1 ]] || { echo "Usage: $0 $1" >&2; exit 2; }
        city=ON
        native=OFF
        level=BA
        spot=1991.9,10.9,-1711.3,0
        ;;
    --diagnostic|--native-only|--gpu-profile)
        if [[ "$1" == --gpu-profile ]]; then gpu_profile=ON; fi
        if [[ "$1" != --diagnostic ]]; then native=ON; fi
        level="${2:-BA}"
        spot="${3:-1991.9,10.9,-1711.3,-178.6}"
        if [[ $# != 1 && $# != 3 ]] || [[ ! "$level" =~ ^[A-Za-z0-9_]+$ || ! "$spot" =~ ^-?[0-9]+([.][0-9]+)?(,-?[0-9]+([.][0-9]+)?){3}$ ]]; then
            echo "Usage: $0 {--diagnostic|--native-only|--gpu-profile} [level x,y,z,heading]" >&2
            exit 2
        fi
        ;;
    "") ;;
    *) echo "Usage: $0 [--gurney-cost|--gurney-layers|--gurney|--skin-forward BA|BO|BE|--skin-reverse BA|BO|BE|--particle-forward BA|BO|BE|--particle-reverse BA|BO|BE|--discard-forward BA|BO|BE|--discard-reverse BA|BO|BE|--mip-forward BA|BO|BE|--mip-reverse BA|BO|BE|--audit BA|BO|BE|--world-light BA|BO|BE|--frame-profile BA|BO|BE|--world-profile BA|BO|BE|--combined-forward BA|BO|BE|--combined-reverse BA|BO|BE|--resident BA|BO|BE|--static-batch BA|BO|BE|--batch BA|BO|BE|--level-fast BA|BO|BE|--simulation BA|BO|BE|--visibility BA|BO|BE|--objects BA|BO|BE|--textures BA|BE|BO scalar|neon|preload|--warm-shaders BA|BO|BE|--shaders BA|BO|BE|--layers BA|BO|BE|--barcelona-waits-ab|--barcelona-waits|--barcelona|--barcelona-batch|--barcelona-stream|--barcelona-cache|--barcelona-stages|--barcelona-noop|--barcelona-overlay-gl|--barcelona-overlay|--barcelona-ab|--diagnostic|--native-only|--gpu-profile [level x,y,z,heading]]" >&2; exit 2 ;;
esac
legacy="${LEGACY_XCODE:-$HOME/Downloads/Xcode.app}/Contents/Developer"
bin="$legacy/Toolchains/XcodeDefault.xctoolchain/usr/bin"
if [[ $gurney == ON ]]; then
    world_profile=OFF
    spot=3209,47,587,-90
fi
out=out/ipad4
game_lod=OFF
if [[ -z ${IPAD_ISOLATE:-} && $# == 0 && -f "$out/bo-lod/BO.gpu" ]]; then
    game_lod=ON
    : "${IPAD_LAYER_LOD_METRES:=60}"
    : "${IPAD_NO_DISCARD:=ON}"
fi
mkdir -p "$out"
if [[ ! -f out/deps/gsl/include/gsl/util ]]; then
    curl -fsSL https://codeload.github.com/microsoft/GSL/tar.gz/refs/tags/v4.2.0 -o "$out/gsl.tar.gz"
    echo "2c717545a073649126cb99ebd493fa2ae23120077968795d2c69cbab821e4ac6  $out/gsl.tar.gz" | shasum -a 256 -c -
    mkdir -p out/deps/gsl
    tar -xzf "$out/gsl.tar.gz" -C out/deps/gsl --strip-components=1
fi
if [[ ! -f "$out/sdl-build/libSDL3.a" ]]; then
    tools/build-ipad4-sdl.sh
fi
if [[ ! -f "$out/ffmpeg-armv7/lib/libavformat.a" ]]; then
    tools/build-ipad4-ffmpeg.sh
fi
build=out/build/ipad4
cmake -S . -B "$build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/ipad4-toolchain.cmake" -DCMAKE_BUILD_TYPE=Release "-DIPAD_ISOLATE=${IPAD_ISOLATE:-}" \
    "-DIPAD_SCENE_EIGHTHS=${IPAD_SCENE_EIGHTHS:-0}" \
    "-DIPAD_WORLD_UNIFORMS=${IPAD_WORLD_UNIFORMS:-$world_uniforms}" \
    "-DIPAD_GAME_LOD=$game_lod" \
    "-DIPAD_LAYER_LOD_METRES=${IPAD_LAYER_LOD_METRES:-0}" \
    "-DIPAD_STRIP_NORMALS=${IPAD_STRIP_NORMALS:-OFF}" \
    "-DIPAD_PREPARED_MATERIAL=${IPAD_PREPARED_MATERIAL:-OFF}" \
    "-DIPAD_LAYER_GAPS=${IPAD_LAYER_GAPS:-OFF}" \
    "-DIPAD_LAYER_UV16=${IPAD_LAYER_UV16:-OFF}" \
    "-DIPAD_SOLO_VBO=${IPAD_SOLO_VBO:-OFF}" \
    "-DIPAD_BAKE_POTENTIAL_PROBE=${IPAD_BAKE_POTENTIAL_PROBE:-OFF}" \
    "-DIPAD_GEOMETRY_PROBE=${IPAD_GEOMETRY_PROBE:-OFF}" \
    "-DIPAD_PVS_MODE=${IPAD_PVS_MODE:-OFF}" \
    "-DIPAD_HLOD_PROBE=${IPAD_HLOD_PROBE:-OFF}" \
    "-DIPAD_ORDER_PROBE=${IPAD_ORDER_PROBE:-OFF}" \
    "-DIPAD_RESIDENCY_AUDIT=${IPAD_RESIDENCY_AUDIT:-OFF}" \
    "-DIPAD_GURNEY_SHOTS=${IPAD_GURNEY_SHOTS:-OFF}" \
    "-DIPAD_GURNEY_COST=$gurney_cost" \
    "-DIPAD_STATE_BATCH_MODE=${IPAD_STATE_BATCH_MODE:-both}" \
    "-DIPAD_SECTOR_METRES=${IPAD_SECTOR_METRES:-16}" \
    "-DIPAD_RASTER_TEST=${IPAD_RASTER_TEST:-OFF}" \
    "-DIPAD_BO_WORLD=${IPAD_BO_WORLD:-OFF}" \
    "-DIPAD_SECTORS=${IPAD_SECTORS:-OFF}" \
    "-DIPAD_WORLD_ATLAS=${IPAD_WORLD_ATLAS:-OFF}" \
    "-DIPAD_STATE_BATCH_COMPARE=${IPAD_STATE_BATCH_COMPARE:-OFF}" \
    "-DIPAD_GEOMETRY_CPU_COMPARE=${IPAD_GEOMETRY_CPU_COMPARE:-OFF}" \
    "-DIPAD_LAYER_CPU_COMPARE=${IPAD_LAYER_CPU_COMPARE:-OFF}" \
    "-DIPAD_HUD_COMPARE=${IPAD_HUD_COMPARE:-OFF}" \
    "-DIPAD_MIST_COMPARE=${IPAD_MIST_COMPARE:-OFF}" \
    "-DIPAD_EFFECT_COMPARE=${IPAD_EFFECT_COMPARE:-OFF}" \
    "-DIPAD_EFFECT_ATLAS=${IPAD_EFFECT_ATLAS:-ON}" \
    "-DIPAD_FLIP_COMPARE=${IPAD_FLIP_COMPARE:-OFF}" \
    "-DIPAD_WATER_LAYERS=${IPAD_WATER_LAYERS:-OFF}" \
    "-DIPAD_WATER_SNAPSHOT=${IPAD_WATER_SNAPSHOT:-OFF}" \
    "-DIPAD_WATER_SHOTS=${IPAD_WATER_SHOTS:-OFF}" \
    "-DIPAD_SWAP_MODE=${IPAD_SWAP_MODE:-off}" \
    "-DIPAD_SIZE_PROBE=${IPAD_SIZE_PROBE:-OFF}" \
    "-DIPAD_POSITION_MODE=${IPAD_POSITION_MODE:-off}" \
    "-DIPAD_MATERIAL_MODE=${IPAD_MATERIAL_MODE:-off}" \
    "-DIPAD_ENTITY_MODE=${IPAD_ENTITY_MODE:-off}" \
    "-DIPAD_PV_MODE=${IPAD_PV_MODE:-off}" \
    "-DIPAD_TICK_MODE=${IPAD_TICK_MODE:-off}" \
    "-DIPAD_INDEX_MODE=${IPAD_INDEX_MODE:-off}" \
    "-DIPAD_RETINA_RGB565=${IPAD_RETINA_RGB565:-OFF}" \
    "-DIPAD_RETINA_QUARTER=${IPAD_RETINA_QUARTER:-OFF}" \
    "-DIPAD_GURNEY_LAYERS=$gurney_layers" \
    "-DIPAD_GURNEY=$gurney" \
    "-DIPAD_RETINA_LIMIT_RANGE=${IPAD_RETINA_LIMIT_RANGE:-OFF}" \
    "-DIPAD_RETINA_PROFILE=${IPAD_RETINA_PROFILE:-OFF}" \
    "-DIPAD_DIRECT_PRESENT=${IPAD_DIRECT_PRESENT:-OFF}" \
    "-DIPAD_GPU_SKIN=${IPAD_GPU_SKIN:-OFF}" \
    "-DIPAD_DYNAMIC_BATCH=${IPAD_DYNAMIC_BATCH:-OFF}" \
    "-DIPAD_STATIC_EBO=${IPAD_STATIC_EBO:-OFF}" \
    "-DIPAD_GROUP_OPAQUE=${IPAD_GROUP_OPAQUE:-OFF}" \
    "-DIPAD_STAGING_TRACE=$staging_trace" \
    "-DIPAD_RELEASE_LEVEL_VERTICES=${IPAD_RELEASE_LEVEL_VERTICES:-$release_vertices}" \
    "-DIPAD_DIRECT_RIG=${IPAD_DIRECT_RIG:-$direct_rig}" "-DIPAD_RIG_COMPARE=${IPAD_RIG_COMPARE:-OFF}" \
    "-DIPAD_SKIN_ORDER=$skin_order" "-DIPAD_COMPACT_SKIN=${IPAD_COMPACT_SKIN:-$compact_skin}" \
    "-DIPAD_PARTICLE_REDUCED=${IPAD_PARTICLE_REDUCED:-OFF}" \
    "-DIPAD_PARTICLE_ORDER=$particle_order" "-DIPAD_DISCARD_ORDER=$discard_order" "-DIPAD_MIP_ORDER=$mip_order" "-DIPAD_LEVEL_BUFFERS=$level_buffers" "-DIPAD_ALGORITHM_AUDIT=$algorithm_audit" "-DIPAD_WORLD_LIGHT=$world_light" "-DIPAD_WORLD_PROFILE=$world_profile" "-DIPAD_LEVEL_COMPARE=$level_compare" "-DIPAD_SIM_COMPARE=$simulation_compare" "-DIPAD_VISIBILITY_COMPARE=$visibility_compare" "-DIPAD_OBJECT_COMPARE=$object_compare" "-DIPAD_TEXTURE_MODE=$texture_mode" "-DIPAD_PREWARM=$prewarm" "-DIPAD_SHADER_TRACE=$shader_trace" "-DIPAD_LAYER_COMPARE=$layer_compare" "-DIPAD_COMBINED_ORDER=$combined_order" "-DIPAD_RESIDENT_COMPARE=$resident_compare" "-DIPAD_STATIC_COMPARE=$static_compare" "-DIPAD_BATCH_COMPARE=$batch_compare" "-DIPAD_STREAM_COMPARE=$stream_compare" "-DIPAD_CACHE_COMPARE=$cache_compare" "-DIPAD_GL_STAGES=$stages" "-DIPAD_NOOP_COMPARE=$noop" "-DIPAD_OVERLAY_GL=$overlay_gl" "-DIPAD_OVERLAY_COMPARE=$overlay_compare" "-DIPAD_WAIT_COMPARE=$wait_compare" "-DIPAD_WAIT_TRACE=$wait_trace" "-DIPAD_CITY_COMPARE=$compare" "-DIPAD_CITY_ROUTE=$city" "-DIPAD_GPU_PROFILE=$gpu_profile" "-DIPAD_NATIVE_ONLY=$native" "-DIPAD_DIAGNOSTIC_LEVEL=$level" "-DIPAD_DIAGNOSTIC_SPOT=$spot"
cmake --build "$build" --target thug2_ios -j 8
if [[ -n ${IPAD_ISOLATE:-} ]]; then
    out="$out/isolation/$level/$IPAD_ISOLATE"
    mkdir -p "$out"
elif [[ $gurney == ON ]]; then
    out="$out/gurney"
    if [[ $gurney_cost == ON ]]; then out="$out-cost"
    elif [[ $gurney_layers == ON ]]; then out="$out-layers"; fi
    mkdir -p "$out"
elif [[ ${IPAD_RASTER_TEST:-OFF} == ON ]]; then
    out="$out/raster-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_BO_WORLD:-OFF} == ON ]]; then
    out="$out/bo-world"
    mkdir -p "$out"
elif [[ ${IPAD_SECTORS:-OFF} == ON ]]; then
    out="$out/sectors-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_WORLD_ATLAS:-OFF} == ON ]]; then
    out="$out/worldatlas-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_STATE_BATCH_COMPARE:-OFF} == ON ]]; then
    out="$out/statebatch-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_GEOMETRY_CPU_COMPARE:-OFF} == ON ]]; then
    out="$out/geomcpu-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_LAYER_CPU_COMPARE:-OFF} == ON ]]; then
    out="$out/layercpu-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_HUD_COMPARE:-OFF} == ON ]]; then
    out="$out/hud-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_MIST_COMPARE:-OFF} == ON ]]; then
    out="$out/mist-$level-profile"
    mkdir -p "$out"
elif [[ "$level" == DJ && "$city" == ON ]]; then
    if [[ ${IPAD_FLIP_COMPARE:-OFF} == ON ]]; then
        if [[ ${IPAD_WATER_SHOTS:-OFF} == ON ]]; then out="$out/flip-shots-DJ-profile"
        else out="$out/flip-DJ-profile"; fi
    elif [[ ${IPAD_WATER_LAYERS:-OFF} == ON ]]; then
        out="$out/water-layers-DJ-profile"
    elif [[ ${IPAD_WATER_SNAPSHOT:-OFF} == ON ]]; then
        out="$out/freeze-DJ-profile"
    elif [[ ${IPAD_WATER_SHOTS:-OFF} == ON ]]; then
        out="$out/water-shots-DJ-profile"
    else
        out="$out/water-DJ-profile"
    fi
    mkdir -p "$out"
elif [[ ${IPAD_SWAP_MODE:-off} != off ]]; then
    out="$out/$IPAD_SWAP_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_SIZE_PROBE:-OFF} == ON ]]; then
    out="$out/sizeprobe-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_POSITION_MODE:-off} == posbase || ${IPAD_POSITION_MODE:-off} == pos16 ]]; then
    out="$out/$IPAD_POSITION_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_MATERIAL_MODE:-off} != off ]]; then
    out="$out/$IPAD_MATERIAL_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_ENTITY_MODE:-off} != off ]]; then
    out="$out/entity-$IPAD_ENTITY_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_PV_MODE:-off} != off ]]; then
    out="$out/$IPAD_PV_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_TICK_MODE:-off} != off ]]; then
    out="$out/$IPAD_TICK_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_INDEX_MODE:-off} != off ]]; then
    out="$out/$IPAD_INDEX_MODE-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_RETINA_RGB565:-OFF} == ON ]]; then
    out="$out/rgb565-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_RETINA_QUARTER:-OFF} == ON ]]; then
    out="$out/quarter-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_EFFECT_COMPARE:-OFF} == ON ]]; then
    out="$out/effect-test-$level-profile"
    mkdir -p "$out"
elif [[ ${IPAD_PARTICLE_ROUTE:-OFF} == ON && "$city" == ON ]]; then
    out="$out/particles-$level-profile"
    mkdir -p "$out"
fi
if [[ -n ${IPAD_RU_PREVIEW:-} ]]; then
    out="$out/ru-preview"
    mkdir -p "$out"
fi
stage=$(mktemp -d "$out/package.XXXXXX")
cleanup_ipad_package() {
    # Keep the previous payload recoverable if installing the new one failed.
    if [[ -d "$stage/previous" && ! -e "$out/Payload" ]]; then
        mv "$stage/previous" "$out/Payload" || return 1
    fi
    rm -rf -- "$stage"
}
trap cleanup_ipad_package EXIT
app="$stage/Payload/THUG2.app"
data=out/macos-game-data/Data
mkdir -p "$app"
if [[ $game_lod == ON ]]; then
    cp "$PWD/out/ipad4/bo-lod"/BO.{far,relief,qem,gpu} "$app/"
fi
if [[ ${IPAD_NO_DISCARD:-OFF} == ON ]]; then touch "$app/no-discard"; fi
cp src/os_ios/Info.plist "$build/THUG2.app/THUG2" "$app/"
xcrun --sdk macosx clang++ -std=c++20 -Isrc -Iout/deps/gsl/include src/os_ios/icon.mm \
    src/formats/image_format.cpp src/base/core/checked_index.cpp -framework AppKit -o "$out/icon"
"$out/icon" "$data/images/MainmenuSprites/THUG_2.img.xbx" "$app"
xcrun --sdk macosx swift tools/bake-menu-font.swift "$data/fonts/small.fnt.xbx" \
    "${THUG2_MENU_TTF:-localization/fonts/anton/Anton-Regular.ttf}" "$app/ru-small.fnt"
cp localization/fonts/anton/OFL.txt "$app/"
if [[ -n ${IPAD_RU_PREVIEW:-} ]]; then
    mkdir "$app/ru-preview"
    cp "$IPAD_RU_PREVIEW/ui.ru.pack" "$IPAD_RU_PREVIEW"/*.s16le "$app/ru-preview/"
fi
if [[ ${IPAD_BO_WORLD:-OFF} == ON ]]; then
    clang++ -O3 -std=c++20 -Isrc -Iout/deps/gsl/include tools/ipad4-render-bench/boston.cpp         src/base/core/checked_index.cpp src/formats/texture_format.cpp src/engine/gfx/texel_decode.cpp -o "$out/compiler"
    "$out/compiler" "$data/levels/BO" "$app/BO.world"
fi
if [[ ${IPAD_ISOLATE:-} == G || ${IPAD_ISOLATE:-} == H || ${IPAD_ISOLATE:-} == I ]]; then
    clang++ -O2 -std=c++20 -Isrc -Iout/deps/gsl/include tools/ipad4-render-bench/far-mesh.cpp src/base/core/checked_index.cpp -o "$out/far-mesh"
    "$out/far-mesh" "$data/levels/BO/BO.scn.xbx" > "$out/meshes.csv"
    python3 tools/ipad4-render-bench/far.py "$out/meshes.csv" "$app/BO.far" "$out/groups.csv" "$IPAD_ISOLATE"
fi
if [[ ${IPAD_ISOLATE:-} == I ]]; then
    clang++ -O3 -std=c++20 -DIPAD_BOXES -Isrc -Iout/deps/gsl/include tools/ipad4-render-bench/facade.cpp \
        src/base/core/checked_index.cpp src/formats/texture_format.cpp src/engine/gfx/texel_decode.cpp -o "$out/facade"
    if [[ ${IPAD_FACADE_WALK:-OFF} == ON ]]; then
        IPAD_FACADE_DRIVE=ON
        cp tools/ipad4-render-bench/BO.walk "$app/BO.walk"
    fi
    if [[ ${IPAD_FACADE_DRIVE:-OFF} == ON ]]; then
        IPAD_FACADE_GPU=ON
        IPAD_FACADE_TIGHT=ON
        touch "$app/BO.drive"
    fi
    if [[ ${IPAD_FACADE_GPU:-OFF} == ON ]]; then
        IPAD_FACADE_QEM=ON
    fi
    bake_args=("$data/levels/BO" "$app/BO.far" "$app/BO.facade" "${IPAD_FACADE_SIZE:-2048}")
    if [[ ${IPAD_FACADE_RELIEF:-OFF} == ON || ${IPAD_FACADE_QEM:-OFF} == ON ]]; then
        bake_args+=("$app/BO.relief")
        if [[ ${IPAD_FACADE_QEM:-OFF} == ON ]]; then
            bake_args+=("$app/BO.qem")
        fi
        IPAD_FACADE_HAZE=ON
    fi
    if [[ ${IPAD_FACADE_TIGHT:-OFF} == ON ]]; then
        BO_TIGHT_CHARTS=1 "$out/facade" "${bake_args[@]}"
    else
        "$out/facade" "${bake_args[@]}"
    fi
    if [[ ${IPAD_FACADE_GPU:-OFF} == ON ]]; then
        python3 tools/ipad4-render-bench/boston-resident.py "$out/groups.csv" "$app/BO.qem" "$app/BO.gpu" "$out"
    fi
    if [[ ${IPAD_FACADE_HAZE:-OFF} == ON ]]; then
        touch "$app/BO.haze"
    fi
fi
plutil -lint "$app/Info.plist"
"$bin/lipo" "$app/THUG2" -verify_arch armv7
ldid -S "$app/THUG2"
(cd "$stage" && zip -qr THUG2.ipa Payload/THUG2.app)
mv "$stage/THUG2.ipa" "$out/THUG2.ipa"
if [[ -d "$out/Payload" ]]; then mv "$out/Payload" "$stage/previous"; fi
mv "$stage/Payload" "$out/Payload"
echo "Built $out/THUG2.ipa (requires separate Data folder on device)"
