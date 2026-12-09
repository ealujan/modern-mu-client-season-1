#!/usr/bin/env bash
# The RmlUi spike's pictures (throwaway, never merged): the client enters Lorencia through GodotMuFakeServer in a virtual
# X screen, as record_muret.sh does. For 1920x1080 and 2560x1440, two runs each (before: the ported interface, with the
# ported inventory opened by a held V; after: MURET_SPIKE_RMLUI=bar,inventory,chat,tooltip,login,selection, the RmlUi
# documents in its place), and in each run four pictures of the same client run:
#   servers-<mode>-<W>x<H>.png    the server list, held by MURET_SPIKE_HOLD_LOGIN (6 s), grabbed 4 s into the hold
#   login-<mode>-<W>x<H>.png      the account window, held the same way, grabbed 4 s into its hold
#   selection-<mode>-<W>x<H>.png  the character selection, 3 s after the list (it enters after 5 s)
#   game-<mode>-<W>x<H>.png       Lorencia, as before
# The logs of every run stay in the output folder, and the lines of main.log that mention rml, RmlUi or a warning are
# printed (at most 40 per run) so RmlUi's own parse and layout messages reach the job log.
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
# Seconds each login hold lasts, and how far into it the picture is grabbed; the selection's steps to wait before it
# enters (at 60 steps per second) and the seconds after the list when its picture is grabbed.
hold="${HOLD:-6}"
hold_grab="${HOLD_GRAB:-4}"
enter_steps="${ENTER_STEPS:-300}"
selection_grab="${SELECTION_GRAB:-3}"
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
        spike=(MURET_SPIKE_RMLUI=bar,inventory,chat,tooltip,login,selection)
    fi
    env "${spike[@]}" MURET_SPIKE_HOLD_LOGIN="$hold" MURET_SPIKE_AUTOENTER="$enter_steps" \
        MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret "$bin/main" --config "$log/client.ini" \
        --data "$data" --host 127.0.0.1 --port "$port" --auto-login --pacing smooth --resolution "${width}x${height}" \
        --stats > "$log/main.log" 2>&1 &
    pids+=($!)

    # The login: AutoLogin waits $hold s before choosing the server (the server list shows) and again before sending the
    # account (the account window shows); each picture is grabbed $hold_grab s into its hold.
    wait_for "$log/main.log" "spike: holds the server choice" 90 || { tail -30 "$log/main.log"; cat "$log/server.log"; return 1; }
    sleep "$hold_grab"
    grab "$out/servers-$tag.png" "$width" "$height"
    wait_for "$log/main.log" "spike: holds the account" 60 || { tail -30 "$log/main.log"; return 1; }
    sleep "$hold_grab"
    grab "$out/login-$tag.png" "$width" "$height"
    # The selection: MURET_SPIKE_AUTOENTER makes the scene enter with the first character after $enter_steps steps.
    wait_for "$log/main.log" "la selección tiene" 90 || { tail -30 "$log/main.log"; cat "$log/server.log"; return 1; }
    sleep "$selection_grab"
    grab "$out/selection-$tag.png" "$width" "$height"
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
    grab "$out/game-$tag.png" "$width" "$height"
    # A few more seconds so --stats prints its frame costs for the game scene.
    sleep 4
    kill "${pids[@]}" 2>/dev/null || true
    wait 2>/dev/null || true
    echo "== $tag: frame costs"
    grep -E '^(FPS|dibujo|etapas)' "$log/main.log" | tail -6 || true
    grep 'RmlUi spike' "$log/main.log" | tail -8 || true
    echo "== $tag: RmlUi and warning lines of main.log (at most 40)"
    grep -iE 'rml|RmlUi|warning' "$log/main.log" | head -40 || true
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
