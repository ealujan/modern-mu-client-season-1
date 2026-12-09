#!/usr/bin/env bash
# The RmlUi spike's pictures (throwaway, never merged): the client enters Lorencia through GodotMuFakeServer in a virtual
# X screen, as record_muret.sh does, and one frame is grabbed. For 1920x1080 and 2560x1440, two runs each:
#   before  the ported HUD, with the ported inventory opened by a held V,
#   after   MURET_SPIKE_RMLUI=bar,inventory,chat,tooltip: the RmlUi documents in place of it.
# Pictures: <before|after>-<W>x<H>.png, and select-<W>.png (the selection screen, to check the clicks' places). Logs of
# every run stay in the output folder.
#
#   labs/godot-mu/scripts/capture_spike.sh <bin folder> <folder with Enc2.dat and Dec1.dat> <output folder>
set -uo pipefail

bin=$(realpath "$1")
keys=$(realpath "$2")
out=$(realpath -m "$3")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
font="${FONT_FILE:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
# Seconds in the world before the frame is taken.
settle="${SETTLE:-6}"
sizes="${SIZES:-1920x1080 2560x1440}"
# The entry cell, the GameServer's F3 03.
start_x=133
start_y=127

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

# A press held for a few steps: the client reads the button once a step.
click() {
    xdotool mousemove "$1" "$2"
    sleep 0.1
    xdotool mousedown 1
    sleep 0.12
    xdotool mouseup 1
}

# The selection's clicks are for 1280 x 720; the layouts keep the 16:9 proportions, so they scale with W / 1280.
scaled() { awk -v v="$1" -v w="$2" 'BEGIN { printf "%d", v * w / 1280 }'; }

grab() { # picture, width, height
    ffmpeg -loglevel error -y -f x11grab -video_size "$2x$3" -i "$DISPLAY" -frames:v 1 "$1"
}

run() { # mode (before|after), width, height, number
    local mode=$1 width=$2 height=$3 number=$4
    local tag="$mode-${width}x${height}"
    local port=$((44500 + number))
    local screen=$((90 + number))
    local log="$out/$tag"
    mkdir -p "$log"
    export DISPLAY=":$screen"
    pids=()
    Xvfb "$DISPLAY" -screen 0 "${width}x${height}x24" -nolisten tcp > "$log/xvfb.log" 2>&1 &
    pids+=($!)
    sleep 1
    "$bin/GodotMuFakeServer" "$keys" "$port" "$start_x" "$start_y" > "$log/server.log" 2>&1 &
    pids+=($!)
    printf '[Video]\nFontFile = "%s"\n' "$font" > "$log/client.ini"
    local spike=()
    if [ "$mode" = after ]; then
        spike=(MURET_SPIKE_RMLUI=bar,inventory,chat,tooltip)
    fi
    env "${spike[@]}" MURET_SPIKE_AUTOENTER=1 MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret "$bin/main" --config "$log/client.ini" \
        --data "$data" --host 127.0.0.1 --port "$port" --auto-login --pacing smooth --resolution "${width}x${height}" \
        --stats > "$log/main.log" 2>&1 &
    pids+=($!)

    # The selection: MURET_SPIKE_AUTOENTER makes the scene enter with the first character about 3 s after the list.
    wait_for "$log/main.log" "la selección tiene" 90 || { tail -30 "$log/main.log"; cat "$log/server.log"; return 1; }
    sleep 2
    if [ "$mode" = before ]; then
        grab "$out/select-$width.png" "$width" "$height"
    fi
    wait_for "$log/server.log" "entering Lorencia" 60 || { tail -40 "$log/main.log"; cat "$log/server.log"; return 1; }
    sleep "$settle"
    if [ "$mode" = before ]; then
        # The pointer over the window so the key reaches it (no window manager), then V held, as the client reads it once a step.
        xdotool mousemove "$((width / 2))" "$((height / 4))"
        sleep 0.3
        xdotool keydown v
        sleep 0.2
        xdotool keyup v
        sleep 1.5
    else
        xdotool mousemove "$((width / 2))" "$((height / 4))"
        sleep 1.5
    fi
    grab "$out/$tag.png" "$width" "$height"
    # A few more seconds so --stats prints its frame costs for the game scene.
    sleep 4
    kill "${pids[@]}" 2>/dev/null || true
    wait 2>/dev/null || true
    echo "== $tag: frame costs"
    grep -E '^(FPS|dibujo|etapas)' "$log/main.log" | tail -6 || true
    grep 'RmlUi spike' "$log/main.log" | tail -8 || true
}

number=0
for size in $sizes; do
    width=${size%x*}
    height=${size#*x}
    for mode in before after; do
        number=$((number + 1))
        if ! run "$mode" "$width" "$height" "$number"; then
            echo "run $mode $size failed; its logs are in $out/$mode-$size" >&2
            kill "${pids[@]}" 2>/dev/null || true
        fi
    done
done
ls -la "$out"/*.png 2>/dev/null || true
