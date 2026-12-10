#!/usr/bin/env bash
# MuRet's own video: the client (main) enters Lorencia through GodotMuFakeServer in a virtual X screen, walks the
# clicks of muret_clicks.txt, and ffmpeg records the screen. The walks the client sends become route.json, which the
# Godot video replays (record_godot.sh). Linux, with Xvfb, xdotool and ffmpeg; Mesa's llvmpipe is enough. It waits on
# two lines of the client's log ("la selección tiene" and "dibujo"): if those messages change, change them here.
#
#   labs/godot-mu/scripts/record_muret.sh <bin folder> <folder with Enc2.dat and Dec1.dat> <output folder>
#
# The bin folder holds main and GodotMuFakeServer. The server keys are the GameServer's (the research repo's
# gameserver/evidence/keyfiles); the client's own pair comes from Client/assets/Data.
set -euo pipefail

bin=$(realpath "$1")
keys=$(realpath "$2")
out=$(realpath -m "$3")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
width=1280
height=720
fps=30
port="${PORT:-44405}"
screen="${SCREEN_NUMBER:-91}"
font="${FONT_FILE:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
clicks="$here/muret_clicks.txt"
# The entry cell, the GameServer's F3 03 (the cell the lab's cable entered).
start_x=133
start_y=127

mkdir -p "$out"
export DISPLAY=":$screen"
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

Xvfb "$DISPLAY" -screen 0 "${width}x${height}x24" -nolisten tcp > "$out/xvfb.log" 2>&1 &
pids+=($!)
sleep 1
"$bin/GodotMuFakeServer" "$keys" "$port" "$start_x" "$start_y" > "$out/server.log" 2>&1 &
pids+=($!)
printf '[Video]\nFontFile = "%s"\n' "$font" > "$out/client.ini"
MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret "$bin/main" --config "$out/client.ini" --data "$data" \
    --host 127.0.0.1 --port "$port" --auto-login --pacing smooth --resolution "${width}x${height}" --stats \
    > "$out/main.log" 2>&1 &
pids+=($!)

# The selection: the character on the left, then Connect (their places at 1280 x 720).
wait_for "$out/main.log" "la selección tiene" 60
sleep 3
click 330 500
sleep 1
click 1015 640
wait_for "$out/server.log" "entering Lorencia" 30
sleep 4

seconds=$(awk 'END { print $1 + 6 }' "$clicks")
start=$(date +%s.%N)
ffmpeg -loglevel error -y -f x11grab -framerate "$fps" -video_size "${width}x${height}" -i "$DISPLAY" \
    -t "$seconds" -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p "$out/muret.mp4" &
recorder=$!
while read -r at x y; do
    [[ -z "$at" || "$at" == \#* ]] && continue
    pause=$(awk -v start="$start" -v at="$at" -v now="$(date +%s.%N)" 'BEGIN { p = start + at - now; print (p > 0 ? p : 0) }')
    sleep "$pause"
    click "$x" "$y"
done < "$clicks"
wait "$recorder"

python3 -I "$here/make_route.py" "$out/server.log" "$start" "$start_x" "$start_y" "$seconds" > "$out/route.json"
grep -E '^(FPS|dibujo)' "$out/main.log" | tail -4
echo "wrote $out/muret.mp4 and $out/route.json"
