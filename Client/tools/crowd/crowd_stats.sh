#!/usr/bin/env bash
# The crowd scene's frame costs: Lorencia with 150 monsters around the hero (CrowdServer), the client under Xvfb with
# --renderer opengl and then --renderer gpu, --stats, --auto-login and --auto-enter, at 1280x720 for 20 s each, VSync
# off and no FPS cap. Prints the client's --stats lines of each run. See Client/tools/crowd/README.md.
#
#   Client/tools/crowd/crowd_stats.sh <folder with main and CrowdServer> <folder with Enc2.dat and Dec1.dat> <output folder>
#
# SIZE, STATS_SECONDS, DATA and FONT_FILE change the defaults. Needs Xvfb, and Mesa's llvmpipe (OpenGL) and lavapipe
# (Vulkan, for the gpu renderer).
set -uo pipefail

bin=$(realpath "$1")
keys=$(realpath "$2")
out=$(realpath -m "$3")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
font="${FONT_FILE:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
size="${SIZE:-1280x720}"
stats_seconds="${STATS_SECONDS:-20}"
# Seconds to reach the world: the login, the selection's wait and the loading (lavapipe is slow).
enter_timeout=180
# The stats lines the client prints (SceneRuns.cpp).
stats_pattern='^(FPS|dibujo|GPU:|etapas)'
# What the client says about the renderer it runs on, at the start.
renderer_pattern='SDL GPU|GL_RENDERER|OpenGL|Renderer:'

mkdir -p "$out"
pids=()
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

# The client first, by its name, with time to close; then the Xvfb and the server.
stop() {
    pkill -TERM -x main 2>/dev/null || true
    for _ in $(seq 20); do
        pgrep -x main > /dev/null || break
        sleep 0.5
    done
    pkill -KILL -x main 2>/dev/null || true
    kill "${pids[@]}" 2>/dev/null || true
    wait 2>/dev/null || true
}

run() { # renderer, number
    local renderer=$1 number=$2
    local log="$out/$renderer"
    local port=$((44600 + 2 * number))
    mkdir -p "$log"
    export DISPLAY=":$((80 + number))"
    pids=()
    Xvfb "$DISPLAY" -screen 0 "${size}x24" -nolisten tcp > "$log/xvfb.log" 2>&1 &
    pids+=($!)
    sleep 1
    "$bin/CrowdServer" "$keys" "$port" > "$log/server.log" 2>&1 &
    pids+=($!)
    printf '[Video]\nFontFile = "%s"\n' "$font" > "$log/client.ini"
    MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret \
        "$bin/main" --config "$log/client.ini" --data "$data" --host 127.0.0.1 --port "$port" \
        --auto-login --auto-enter --renderer "$renderer" --resolution "$size" --vsync off --max-fps 0 --stats \
        > "$log/main.log" 2>&1 &
    pids+=($!)
    if wait_for "$log/server.log" "the crowd is in" "$enter_timeout"; then
        sleep "$stats_seconds"
    else
        tail -40 "$log/main.log"
        cat "$log/server.log"
    fi
    stop
    echo "== crowd, $renderer, $size, ${stats_seconds} s: the client's last stats lines"
    {
        grep -E "$renderer_pattern" "$log/main.log" | head -4
        grep -E "$stats_pattern" "$log/main.log" | tail -16
    } | tee "$out/stats-$renderer.txt"
}

run opengl 1
run gpu 2
