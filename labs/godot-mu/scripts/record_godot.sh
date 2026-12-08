#!/usr/bin/env bash
# The Godot video: the project renders the route of MuRet's video (record_muret.sh) in Godot's Movie Maker mode, a
# frame every 1/30 s whatever the machine's speed, then ffmpeg joins the frames. Linux, with Xvfb; Mesa's lavapipe
# (Vulkan on the CPU) is enough, at about a second a frame.
#
#   labs/godot-mu/scripts/record_godot.sh <godot binary> <export folder> <route.json> <output folder>
set -euo pipefail

godot=$(realpath "$1")
export_dir=$(realpath "$2")
route=$(realpath "$3")
out=$(realpath -m "$4")
here=$(dirname "$(realpath "$0")")
project=$(realpath "$here/../godot")
fps=30

rm -rf "$out/frames"
mkdir -p "$out/frames"
xvfb-run -a -s "-screen 0 1280x720x24" "$godot" --path "$project" --rendering-driver vulkan \
    --write-movie "$out/frames/frame.png" --fixed-fps "$fps" -- --data "$export_dir" --route "$route" --orbit \
    > "$out/godot.log" 2>&1 || true
grep -E 'recorded in|SCRIPT ERROR' "$out/godot.log" || true
ffmpeg -loglevel error -y -framerate "$fps" -i "$out/frames/frame%08d.png" -c:v libx264 -preset slow -crf 18 \
    -pix_fmt yuv420p "$out/godot.mp4"
echo "wrote $out/godot.mp4"
