#!/usr/bin/env bash
# The SDL GPU spike's pictures and frame costs (throwaway, never merged; docs/superpowers/specs/
# 2026-12-08-engine-upgrade-design.md, "Spike"). For each renderer, OpenGL on Mesa's llvmpipe (gl) and SDL GPU's Vulkan
# on Mesa's lavapipe (gpu, MURET_RENDERER=gpu), three runs of the client against GodotMuFakeServer in a virtual X screen
# of $SIZE, with VSync off and no FPS cap:
#   servers-<renderer>.png  the server list, $SERVERS_GRAB s after start (no automatic login)
#   game-<renderer>.png     Lorencia, $SETTLE s after the world entry
#   crowd-<renderer>.png    Lorencia with 150 monsters around the hero (the server's "multitud"), whose --stats lines
#                           over $STATS_SECONDS s are the frame cost
# and one more gpu run of the game with SDL GPU's validation layers (MURET_GPU_DEBUG=1), whose messages are counted.
# Last, a video of the crowd from each renderer at $VIDEO_SIZE, both grabbed at $VIDEO_FPS frames a second (below what
# lavapipe draws, so the picture is what compares; the client's own cap starts at 25), joined side by side with labels
# in lado-a-lado.mp4 ($VIDEO_SECONDS s; VIDEO_SECONDS=0 skips it).
# The selection enters by itself (MURET_SPIKE_AUTOENTER, the spike's hook in CharacterSelectScene.cpp). The gpu runs go
# under gdb, which prints every thread's stack if the client crashes (gdb sees the signal before Crashpad's handler).
#
#   labs/godot-mu/scripts/capture_gpu_spike.sh <bin folder> <folder with Enc2.dat and Dec1.dat> <output folder>
set -uo pipefail

bin=$(realpath "$1")
keys=$(realpath "$2")
out=$(realpath -m "$3")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
font="${FONT_FILE:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
size="${SIZE:-1280x720}"
width=${size%x*}
height=${size#*x}
settle="${SETTLE:-6}"
servers_grab="${SERVERS_GRAB:-10}"
stats_seconds="${STATS_SECONDS:-20}"
video_size="${VIDEO_SIZE:-960x540}"
video_fps="${VIDEO_FPS:-15}"
video_seconds="${VIDEO_SECONDS:-20}"
# The entry cell, the GameServer's F3 03.
start_x=133
start_y=127

mkdir -p "$out"
pids=()
log=""
cleanup() { kill "${pids[@]}" 2>/dev/null || true; }
trap cleanup EXIT

wait_for() { # file, text, seconds
    for _ in $(seq "$3"); do
        grep -q "$2" "$1" 2>/dev/null && return 0
        sleep 1
    done
    echo "timed out waiting for '$2' in $1" >&2
    return 1
}

grab() { # picture
    ffmpeg -loglevel error -y -f x11grab -video_size "${width}x${height}" -i "$DISPLAY" -frames:v 1 "$1"
}

start() { # tag, renderer, number, server mode, extra environment...
    local tag=$1 renderer=$2 number=$3 mode=$4
    shift 4
    local port=$((44600 + 2 * number))
    log="$out/$tag"
    mkdir -p "$log"
    export DISPLAY=":$((80 + number))"
    pids=()
    Xvfb "$DISPLAY" -screen 0 "${width}x${height}x24" -nolisten tcp > "$log/xvfb.log" 2>&1 &
    pids+=($!)
    sleep 1
    "$bin/GodotMuFakeServer" "$keys" "$port" "$start_x" "$start_y" $mode > "$log/server.log" 2>&1 &
    pids+=($!)
    printf '[Video]\nFontFile = "%s"\n' "$font" > "$log/client.ini"
    local gpu=()
    local debugger=()
    if [ "$renderer" = gpu ]; then
        gpu=(MURET_RENDERER=gpu)
        debugger=(gdb -q -batch -ex 'set pagination off' -ex 'handle SIGTERM nostop noprint pass'
            -ex 'handle SIGPIPE nostop noprint pass' -ex run -ex 'thread apply all bt 30' --args)
    fi
    env "${gpu[@]}" "$@" MURET_SPIKE_AUTOENTER=120 MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret \
        "${debugger[@]}" "$bin/main" --config "$log/client.ini" --data "$data" --host 127.0.0.1 --port "$port" \
        ${LOGIN:-} --resolution "$size" --vsync off --max-fps 0 --stats > "$log/main.log" 2>&1 &
    pids+=($!)
}

# The client first, by its name (under gdb its pid is gdb's), with time to close and for gdb to print; then the rest.
stop() {
    pkill -TERM -x main 2>/dev/null || true
    for _ in $(seq 20); do
        pgrep -x main > /dev/null || break
        sleep 0.5
    done
    pkill -KILL -x main 2>/dev/null || true
    sleep 1
    kill "${pids[@]}" 2>/dev/null || true
    wait 2>/dev/null || true
    if grep -q 'received signal' "$log/main.log" 2>/dev/null; then
        echo "== the client crashed in $log: gdb's stacks"
        sed -n '/received signal/,$p' "$log/main.log" | head -120
    fi
}

enter() { # tag
    wait_for "$out/$1/server.log" "entering Lorencia" 120 || { tail -40 "$out/$1/main.log"; cat "$out/$1/server.log"; return 1; }
    sleep "$settle"
}

number=0
for renderer in gl gpu; do
    number=$((number + 1))
    LOGIN="" start "servers-$renderer" "$renderer" "$number" ""
    sleep "$servers_grab"
    grab "$out/servers-$renderer.png"
    stop

    number=$((number + 1))
    LOGIN=--auto-login start "game-$renderer" "$renderer" "$number" ""
    enter "game-$renderer" && grab "$out/game-$renderer.png"
    stop

    number=$((number + 1))
    LOGIN=--auto-login start "crowd-$renderer" "$renderer" "$number" multitud
    if enter "crowd-$renderer"; then
        grab "$out/crowd-$renderer.png"
        sleep "$stats_seconds"
    fi
    stop
    echo "== crowd-$renderer: the last frame costs"
    grep -E '^(SDL GPU|GL_RENDERER|FPS|dibujo|etapas)' "$out/crowd-$renderer/main.log" | tail -16 || true
done

number=$((number + 1))
LOGIN=--auto-login start "validation-gpu" gpu "$number" "" MURET_GPU_DEBUG=1
enter "validation-gpu"
sleep 4
stop
echo "== SDL GPU validation: messages in the game run"
grep -ciE 'validation|VUID' "$out/validation-gpu/main.log" || true
grep -iE 'validation|VUID' "$out/validation-gpu/main.log" | sort | uniq -c | sort -rn | head -20 | cut -c1-400 || true
ls -la "$out"/*.png 2>/dev/null || true

[ "$video_seconds" -gt 0 ] || exit 0
size=$video_size
width=${size%x*}
height=${size#*x}
for renderer in gl gpu; do
    number=$((number + 1))
    LOGIN=--auto-login start "video-$renderer" "$renderer" "$number" multitud
    if enter "video-$renderer"; then
        ffmpeg -loglevel error -y -f x11grab -draw_mouse 0 -framerate "$video_fps" -video_size "${width}x${height}" \
            -i "$DISPLAY" -t "$video_seconds" -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p \
            "$out/video-$renderer.mp4"
    fi
    stop
    echo "== video-$renderer: frame rate while recording"
    grep -E '^FPS' "$out/video-$renderer/main.log" | tail -4 || true
done
label() { # text
    echo "drawtext=fontfile=$font:text='$1':fontsize=26:fontcolor=white:box=1:boxcolor=black@0.6:boxborderw=10:x=(w-tw)/2:y=14"
}
if [ -f "$out/video-gl.mp4" ] && [ -f "$out/video-gpu.mp4" ]; then
    ffmpeg -loglevel error -y -i "$out/video-gl.mp4" -i "$out/video-gpu.mp4" -filter_complex \
        "[0:v]$(label 'OpenGL (hoy)')[a];[1:v]$(label 'SDL GPU sobre Vulkan (spike)')[b];[a][b]hstack=inputs=2,format=yuv420p[v]" \
        -map '[v]' -c:v libx264 -preset slow -crf 26 -movflags +faststart "$out/lado-a-lado.mp4"
    ls -la "$out"/*.mp4
fi
