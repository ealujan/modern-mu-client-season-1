"""Our interface next to MuMain's, window by window, at 1024 x 768 (throwaway, on the spike branch).

    compare_sheet.py <our catalog folder> <MuMain catalog folder> <output folder>

Our pictures are <number>-<name>.png (capture_catalog.sh); MuMain's <number>-<theme>-<name>.png (mumain_catalog.py).
Each row is one window: ours, MuMain's legacy theme (the original Season 6 look) and its modern theme. Writes
comparacion-<page>.png, ten rows a page.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
BOLD = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'

# (caption, our name, MuMain's name)
PAIRS = [
    ('Lista de servidores', 'servidores', 'servidores'),
    ('Login', 'login', 'login'),
    ('Selección de personaje', 'seleccion', 'seleccion'),
    ('Crear personaje', 'crear-personaje', 'crear-personaje'),
    ('El HUD', 'juego', 'juego'),
    ('Personaje (C)', 'personaje', 'personaje'),
    ('Inventario (I)', 'inventario', 'inventario'),
    ('Ayuda del arma', 'ayuda-espada', 'ayuda-arma'),
    ('Ayuda de las alas', 'ayuda-alas', 'ayuda-alas'),
    ('Personaje e inventario', 'personaje-e-inventario', 'personaje-e-inventario'),
    ('Grupo (P)', 'grupo', 'grupo'),
    ('Guild (G)', 'guild', 'guild'),
    ('Misiones (T)', 'misiones', 'misiones'),
    ('Amigos (F)', 'amigos', 'amigos'),
    ('Mover de mapa (M)', 'mover', 'mover'),
    ('Comandos (D)', 'comandos', 'comandos'),
    ('Ayuda (F1)', 'ayuda-1', 'ayuda'),
    ('Chat', 'chat-escribiendo', 'chat'),
    ('Aviso del servidor', 'aviso', 'preview-notices'),
    ('Menú (Esc)', 'menu', 'menu'),
    ('Opciones', 'opciones', 'win-option'),
    ('Baúl', 'baul', 'win-storage'),
    ('Tienda de NPC', 'tienda-npc', 'win-npcshop'),
    ('Mezcla del Chaos Goblin', 'caos', 'win-mix'),
    ('Tienda personal', 'tienda-personal', 'win-myshop'),
    ('Comercio', 'comercio', 'win-trade'),
    ('Mascotas (entrenador / ventana de mascota)', 'entrenador', 'win-pet'),
    ('Blood Castle', 'blood-castle', 'win-bloodcastle'),
    ('Evento (Devil Square)', 'evento', 'win-devilsquare'),
    ('Asedio del castillo', 'asedio', 'win-siege'),
]

W, H, PAD, CAP, HEAD = 600, 450, 20, 40, 110
COLUMNS = ('Nuestro cliente (1.02 portado)', 'MuMain, tema legacy (Season 6 original)', 'MuMain, tema modern')


def find(folder, pattern):
    found = sorted(folder.glob(pattern))
    return found[0] if found else None


def tile(path, label_font):
    if path is None:
        im = Image.new('RGB', (W, H), '#1F2023')
        ImageDraw.Draw(im).text((W // 2, H // 2), 'no tiene esta ventana', font=label_font, fill='#A3A5AB',
                                anchor='mm')
        return im
    return Image.open(path).convert('RGB').resize((W, H), Image.LANCZOS)


def main():
    ours, theirs, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    out.mkdir(parents=True, exist_ok=True)
    title = ImageFont.truetype(BOLD, 28)
    label = ImageFont.truetype(FONT, 20)
    small = ImageFont.truetype(FONT, 17)
    rows = []
    for caption, our_name, their_name in PAIRS:
        mine = find(ours, f'[0-9][0-9]-{our_name}.png')
        legacy = find(theirs, f'*-legacy-{their_name}.png') if their_name else None
        modern = find(theirs, f'*-modern-{their_name}.png') if their_name else None
        print(f'{caption}: {mine and mine.name} | {legacy and legacy.name} | {modern and modern.name}')
        rows.append((caption, (mine, legacy, modern)))
    for page, start in enumerate(range(0, len(rows), 10), 1):
        chunk = rows[start:start + 10]
        sheet = Image.new('RGB', (3 * W + 4 * PAD, HEAD + len(chunk) * (H + CAP + PAD)), '#111214')
        d = ImageDraw.Draw(sheet)
        d.text((PAD, 20), 'Nuestra interfaz y la de MuMain, ventana por ventana, a 1024x768', font=title, fill='#E7E5DE')
        for k, column in enumerate(COLUMNS):
            d.text((PAD + k * (W + PAD), 70), column, font=small, fill='#9AA6FF')
        for r, (caption, paths) in enumerate(chunk):
            y = HEAD + r * (H + CAP + PAD)
            d.text((PAD, y), caption, font=label, fill='#E7E5DE')
            for k, path in enumerate(paths):
                sheet.paste(tile(path, small), (PAD + k * (W + PAD), y + CAP - 6))
        sheet.save(out / f'comparacion-{page}.png')
        print(f'comparacion-{page}.png', sheet.size)


if __name__ == '__main__':
    main()
