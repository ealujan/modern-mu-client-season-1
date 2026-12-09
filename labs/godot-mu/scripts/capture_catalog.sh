#!/usr/bin/env bash
# The interface catalog (throwaway, on the spike branch): every window the client draws today, in pictures, so Emanuel
# can pick which family to redo next. One run at 1920x1080 with the ported interface: the server list and the account
# window (held by MURET_SPIKE_HOLD_LOGIN), the character selection, then Lorencia with a level 150 Dark Knight
# (GodotMuFakeServer ... catalogo), where the keys open each window and chat lines make the fake server open what an
# NPC opens. Each picture is <number>-<name>.png in the output folder; names.txt maps them to their captions.
#
#   labs/godot-mu/scripts/capture_catalog.sh <bin folder> <folder with Enc2.dat and Dec1.dat> <output folder>
set -uo pipefail

bin=$(realpath "$1")
keys=$(realpath "$2")
out=$(realpath -m "$3")
here=$(dirname "$(realpath "$0")")
repo=$(realpath "$here/../../..")
data="${DATA:-$repo/Client/assets/Data}"
font="${FONT_FILE:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}"
width=1920
height=1080
port=44600
start_x=133
start_y=127

mkdir -p "$out/logs"
: > "$out/names.txt"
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

number=0
shot() { # name, caption
    number=$((number + 1))
    local file
    file=$(printf '%02d-%s.png' "$number" "$1")
    if ! kill -0 "$client" 2>/dev/null; then
        echo "the client is gone before $file" >&2
    fi
    ffmpeg -loglevel error -y -f x11grab -video_size "${width}x${height}" -i "$DISPLAY" -frames:v 1 "$out/$file"
    printf '%s\t%s\n' "$file" "$2" >> "$out/names.txt"
    echo "picture $file: $2"
}

# Keys and clicks held for a few steps: the client reads them once a step.
key() {
    xdotool keydown "$1"
    sleep 0.2
    xdotool keyup "$1"
    sleep "${2:-1.2}"
}

chat() { # a line through the chat field: Enter, the text, Enter
    key Return 0.6
    xdotool type --delay 90 "$1"
    sleep 0.4
    key Return "${2:-1.5}"
}

# The middle of a window that appeared since the HUD picture: python prints "x0 y0 x1 y1" of what changed.
changed_box() { # picture
    python3 "$here/catalog_sheet.py" box "$out/$hud_file" "$out/$1"
}

hover() {
    xdotool mousemove "$1" "$2"
    sleep 1.2
}

export DISPLAY=":95"
Xvfb "$DISPLAY" -screen 0 "${width}x${height}x24" -nolisten tcp > "$out/logs/xvfb.log" 2>&1 &
pids+=($!)
sleep 1
"$bin/GodotMuFakeServer" "$keys" "$port" "$start_x" "$start_y" catalogo > "$out/logs/server.log" 2>&1 &
pids+=($!)
printf '[Video]\nFontFile = "%s"\n' "$font" > "$out/logs/client.ini"
MURET_SPIKE_HOLD_LOGIN=6 MURET_SPIKE_AUTOENTER=420 MU_CLIENT_ACCOUNT=muret MU_CLIENT_PASSWORD=muret \
    "$bin/main" --config "$out/logs/client.ini" --data "$data" --host 127.0.0.1 --port "$port" --auto-login \
    --pacing smooth --resolution "${width}x${height}" > "$out/logs/main.log" 2>&1 &
client=$!
pids+=($client)

# The front end.
wait_for "$out/logs/main.log" "spike: holds the server choice" 90 || { tail -30 "$out/logs/main.log"; exit 1; }
sleep 4
shot servidores "Lista de servidores"
wait_for "$out/logs/main.log" "spike: holds the account" 60 || { tail -30 "$out/logs/main.log"; exit 1; }
sleep 4
shot login "Login (cuenta y contraseña)"
wait_for "$out/logs/main.log" "la selección tiene" 90 || { tail -30 "$out/logs/main.log"; exit 1; }
sleep 3
shot seleccion "Selección de personaje"
wait_for "$out/logs/server.log" "entering Lorencia" 90 || { tail -40 "$out/logs/main.log"; exit 1; }
sleep 7

# The pointer in the world so the keys reach the window (no window manager).
xdotool mousemove 960 300
sleep 1
shot juego "En el juego: el HUD solo"
hud_file=$(printf '%02d-juego.png' "$number")

key c
shot personaje "Personaje (C)"
key c
key i
shot inventario "Inventario (I o V)"
inventory_file=$(printf '%02d-inventario.png' "$number")
read -r ix0 iy0 ix1 iy1 <<< "$(changed_box "$inventory_file")"
echo "inventory box: $ix0 $iy0 $ix1 $iy1"
if [ -n "${ix1:-}" ] && [ "$ix1" -gt "$ix0" ]; then
    s=$(python3 -c "print(($ix1 - $ix0) / 190)")
    hover "$(python3 -c "print(int($ix0 + 25 * $s))")" "$(python3 -c "print(int($iy0 + 210 * $s))")"
    shot ayuda-pocion "Inventario: ayuda de un objeto (poción)"
    hover "$(python3 -c "print(int($ix0 + 35 * $s))")" "$(python3 -c "print(int($iy0 + 119 * $s))")"
    shot ayuda-espada "Inventario: ayuda de un objeto equipado (espada +9)"
    hover "$(python3 -c "print(int($ix0 + 145 * $s))")" "$(python3 -c "print(int($iy0 + 66 * $s))")"
    shot ayuda-alas "Inventario: ayuda de las alas"
    xdotool mousemove 960 300
    sleep 0.5
fi
key c
shot personaje-e-inventario "Personaje e inventario juntos"
key c
key i
key p
shot grupo "Grupo (P)"
key p
key g
shot guild "Guild (G)"
key g
key t
shot misiones "Misiones (T)"
key t
key f
shot amigos "Amigos y mensajes (F)"
key f
key m
shot mover "Mover de mapa (M)"
key m
key d
shot comandos "Comandos (D)"
key d
key F1
shot ayuda-1 "Ayuda de teclas (F1)"
key F1
shot ayuda-2 "Ayuda (F1 otra vez)"
key F1

key Return 0.6
xdotool type --delay 90 "hola a todos"
sleep 0.6
shot chat-escribiendo "Chat: escribiendo"
key Return 1.2
chat "el chat muestra lo que se habla"
chat "y guarda las lineas anteriores"
shot chat "Chat con mensajes"
key F4
shot chat-f4-1 "Chat con F4 (tamaño 2)"
key F4
shot chat-f4-2 "Chat con F4 (tamaño 3)"
key F4
key F4
chat aviso 2
shot aviso "Aviso del servidor"
sleep 3
key s
shot tienda-personal "Tienda personal (S)"
key s
key Escape
shot menu "Menú (Esc)"
key Escape

chat "abrir baul" 2
shot baul "Baúl personal (bodega)"
key Escape
chat "abrir tienda" 2
shot tienda-npc "Tienda de un NPC"
key Escape
chat "abrir caos" 2
shot caos "Mezcla del Chaos Goblin"
key Escape
chat "abrir entrenador" 2
shot entrenador "Entrenador de mascotas"
key Escape
chat "abrir evento" 2
shot evento "NPC de eventos"
key Escape
chat "abrir evento2" 2
shot evento-2 "NPC de eventos (segunda ventana)"
key Escape
chat "abrir sangre" 2
shot blood-castle "Blood Castle (diálogo)"
key Escape
chat "abrir asedio" 2
shot asedio "Asedio del castillo (lista)"
key Escape

sleep 1
kill "${pids[@]}" 2>/dev/null || true
wait 2>/dev/null || true
echo "== server log"
cat "$out/logs/server.log" | tail -40
echo "== main.log: errors and warnings (at most 80)"
grep -iE 'error|warning|no se|falt|ignora' "$out/logs/main.log" | head -80 || true
ls -la "$out"/*.png
