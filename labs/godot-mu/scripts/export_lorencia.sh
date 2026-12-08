#!/usr/bin/env bash
# The files the Godot project loads: Lorencia's terrain and objects through GodotMuExport (the client's readers), every
# object model and the Dark Knight as glTF through mutools (Client/tools/mutools, with its [gltf] extra).
#
#   labs/godot-mu/scripts/export_lorencia.sh <bin folder with GodotMuExport> <output folder>
#
# MUTOOLS overrides the mutools command; DATA the Data folder (Client/assets/Data by default).
set -euo pipefail

bin=$(realpath "$1")
out=$(realpath -m "$2")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
mutools="${MUTOOLS:-mutools}"
# The Dark Knight without equipment: the class's own parts (Client/src/game/Tables/PlayerModels.cpp) on Player.bmd,
# with its stand (1) and walk (13) actions (Client/src/game/Tables/PlayerActions.h).
character_parts=(HelmClass02 ArmorClass02 PantClass02 GloveClass02 BootClass02)
character_actions=(1 13)

mkdir -p "$out/models"
"$bin/GodotMuExport" "$data" "$out/lorencia"
python3 -I -c 'import json, sys; print("\n".join(sorted({o["model"] for o in json.load(open(sys.argv[1]))["objects"]})))' \
    "$out/lorencia/lorencia.json" > "$out/models.txt"
while read -r model; do
    "$mutools" gltf export "$data/$model" --output "$out/models/$(basename "$model" .bmd).glb" > /dev/null
done < "$out/models.txt"
parts=()
for part in "${character_parts[@]}"; do parts+=(--part "$data/player/$part.bmd"); done
actions=()
for action in "${character_actions[@]}"; do actions+=(--action "$action"); done
"$mutools" gltf export "$data/player/Player.bmd" --output "$out/models/DarkKnight.glb" "${parts[@]}" "${actions[@]}" \
    > /dev/null
echo "exported $(wc -l < "$out/models.txt") object models and the Dark Knight to $out"
