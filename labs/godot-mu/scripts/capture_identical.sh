#!/usr/bin/env bash
# The identical interface spike's pictures (throwaway, never merged): the client enters Lorencia through
# GodotMuFakeServer in a virtual X screen, once drawing the bar with the ported code (ported-<W>x<H>) and once with
# RmlUi (rmlui-<W>x<H>, MURET_SPIKE_RMLUI=bar). Each run grabs two frames a second apart (-a and -b), so the comparison
# can leave out the pixels the world changed on its own.
#
#   labs/godot-mu/scripts/capture_identical.sh <bin folder> <folder with Enc2.dat and Dec1.dat> <output folder>
#
# SIZES (default "1024x768 1920x1080"), SETTLE (seconds in the world before the first frame, default 8) and CATALOG
# (non-empty: the fake server's level 150 Dark Knight with a full inventory) change it.
set -uo pipefail

bin=$(realpath "$1")
keys=$(realpath "$2")
out=$(realpath -m "$3")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
spike_dir="${SPIKE_DIR:-$repo/Client/assets/Spike}"
font="${FONT_FILE:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
settle="${SETTLE:-8}"
enter_steps="${ENTER_STEPS:-120}"
sizes="${SIZES:-1024x768 1920x1080}"
catalog="${CATALOG:-}"
# KEYS: keys pressed once in the world, in order (c i p d g open the character, inventory, party, commands and guild
# windows); DRAGONS: the [Video] BarDragons option (auto, shown or hidden).
keys_pressed="${KEYS:-}"
dragons="${DRAGONS:-auto}"
# MOUSE: "x,y" in the center canvas's reference units, where the pointer rests for the pictures (a help shows there).
mouse="${MOUSE:-}"
# STILL (non-empty): MURET_SPIKE_STILL, the world painted black and no help banner, so only the interface can differ.
still="${STILL:-}"
start_x="${START_X:-133}"
start_y="${START_Y:-127}"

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

grab() { # picture, width, height
    ffmpeg -loglevel error -y -f x11grab -video_size "$2x$3" -i "$DISPLAY" -frames:v 1 "$1"
}

run() { # mode (ported|rmlui), width, height, number
    local mode=$1 width=$2 height=$3 number=$4
    local tag="$mode-${width}x${height}"
    local port=$((44600 + number))
    local screen=$((70 + number))
    local log="$out/logs/$tag"
    mkdir -p "$log"
    export DISPLAY=":$screen"
    pids=()
    Xvfb "$DISPLAY" -screen 0 "${width}x${height}x24" -nolisten tcp > "$log/xvfb.log" 2>&1 &
    pids+=($!)
    sleep 1
    local server_args=("$keys" "$port" "$start_x" "$start_y")
    [ -n "$catalog" ] && server_args+=(catalogo)
    "$bin/GodotMuFakeServer" "${server_args[@]}" > "$log/server.log" 2>&1 &
    pids+=($!)
    printf '[Video]\nFontFile = "%s"\nBarDragons = %s\n' "$font" "$dragons" > "$log/client.ini"
    local spike=()
    [ "$mode" = rmlui ] && spike=(MURET_SPIKE_RMLUI=bar "MURET_SPIKE_DIR=$spike_dir")
    [ -n "$still" ] && spike+=(MURET_SPIKE_STILL=1)
    env "${spike[@]}" MURET_SPIKE_SEED=1234 MURET_SPIKE_AUTOENTER="$enter_steps" MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret \
        "$bin/main" --config "$log/client.ini" --data "$data" --host 127.0.0.1 --port "$port" --auto-login \
        --resolution "${width}x${height}" --stats > "$log/main.log" 2>&1 &
    pids+=($!)
    wait_for "$log/server.log" "entering Lorencia" 120 || { tail -30 "$log/main.log"; cat "$log/server.log"; return 1; }
    sleep "$settle"
    # The pointer in the sky, over nothing that answers it (and in the window, so the keys reach it).
    xdotool mousemove "$((width / 2))" "$((height / 5))"
    sleep 1
    for pressed in $keys_pressed; do
        xdotool keydown "$pressed"
        sleep 0.2
        xdotool keyup "$pressed"
        sleep 1.2
    done
    if [ -n "$mouse" ]; then
        # The center canvas (Render::ScreenLayout): s = min(W / 640, H / 480), the area centered.
        read -r mouse_x mouse_y < <(python3 -c "
import sys
w, h = $width, $height
x, y = (float(v) for v in '$mouse'.split(','))
s = min(w / 640, h / 480)
left = (w - round(640 * s)) // 2
top = (h - round(480 * s)) // 2
print(int(left + x * s), int(top + y * s))")
        xdotool mousemove "$mouse_x" "$mouse_y"
        sleep 1.5
    fi
    grab "$out/$tag-a.png" "$width" "$height"
    sleep 1
    grab "$out/$tag-b.png" "$width" "$height"
    kill "${pids[@]}" 2>/dev/null || true
    wait 2>/dev/null || true
    echo "== $tag"
    grep -iE 'rml|warning|error' "$log/main.log" | head -30 || true
}

number=0
for size in $sizes; do
    width=${size%x*}
    height=${size#*x}
    for mode in ported rmlui; do
        number=$((number + 1))
        if ! run "$mode" "$width" "$height" "$number"; then
            echo "run $mode $size failed; its logs are in $out/logs/$mode-$size" >&2
            kill "${pids[@]}" 2>/dev/null || true
        fi
    done
done
ls -la "$out"/*.png 2>/dev/null || true
