"""The interface catalog's helpers (throwaway, on the spike branch).

    catalog_sheet.py box <hud picture> <picture>   prints "x0 y0 x1 y1" of the window that appeared since the HUD one
    catalog_sheet.py diff <picture> <picture>      prints the % of pixels that changed between two pictures
    catalog_sheet.py sheet <folder>                 builds catalogo.png from names.txt and prints what each picture changed
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
BOLD = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'


def changed(hud, picture):
    a = np.asarray(Image.open(hud).convert('L'), dtype=np.int16)
    b = np.asarray(Image.open(picture).convert('L'), dtype=np.int16)
    return np.abs(a - b) > 40


def longest_run(flags):
    best, start, run = (0, 0), None, 0
    for i, f in enumerate(list(flags) + [False]):
        if f and start is None:
            start = i
        if not f and start is not None:
            if i - start > best[1] - best[0]:
                best = (start, i)
            start = None
    return best


def box(hud, picture):
    mask = changed(hud, picture)
    x0, x1 = longest_run(mask.mean(axis=0) > 0.3)
    if x1 - x0 < 20:
        return None
    y0, y1 = longest_run(mask[:, x0:x1].mean(axis=1) > 0.3)
    return x0, y0, x1, y1


def sheet(folder, title=None):
    folder = Path(folder)
    rows = [line.split('\t') for line in (folder / 'names.txt').read_text().splitlines() if '\t' in line]
    rows = [(f, c) for f, c in rows if (folder / f).exists()]
    huds = [f for f, _ in rows if f.endswith('-juego.png')]
    w, h = Image.open(folder / rows[0][0]).size if rows else (1920, 1080)
    tw, cols, pad, cap = 600, 3, 24, 34
    th = round(tw * h / w)
    small = ImageFont.truetype(FONT, 18)
    height = 110 + ((len(rows) + cols - 1) // cols) * (th + cap + pad)
    page = Image.new('RGB', (cols * (tw + pad) + pad, height), '#111214')
    d = ImageDraw.Draw(page)
    heading = title or 'Interfaz actual del cliente (puerto de la 1.02)'
    d.text((pad, 24), f'{heading}, capturas a {w}x{h}', font=ImageFont.truetype(BOLD, 30), fill='#E7E5DE')
    d.text((pad, 66), 'Cada foto es el cliente real con el servidor de prueba. Los archivos sueltos están en la '
           'misma carpeta, a tamaño completo.', font=small, fill='#A3A5AB')
    for k, (name, caption) in enumerate(rows):
        im = Image.open(folder / name).convert('RGB')
        x = pad + (k % cols) * (tw + pad)
        y = 110 + (k // cols) * (th + cap + pad)
        page.paste(im.resize((tw, th), Image.LANCZOS), (x, y))
        d.text((x, y + th + 6), f'{name.split("-")[0]}  {caption}', font=small, fill='#E7E5DE')
        # The HUD picture of the same run: MuMain's names carry the theme as their second part.
        same = [f for f in huds if f.split('-')[1] == name.split('-')[1]] or huds
        if same and same[0] != name:
            hud = folder / same[0]
            m = changed(hud, folder / name)
            b = box(hud, folder / name)
            print(f'{name}: {m.mean() * 100:.1f} % changed, window box {b}')
    page.save(folder / 'catalogo.png')
    print('catalogo.png', page.size)


if __name__ == '__main__':
    if sys.argv[1] == 'box':
        found = box(sys.argv[2], sys.argv[3])
        if found:
            print(*found)
    elif sys.argv[1] == 'diff':
        print(f'{changed(sys.argv[2], sys.argv[3]).mean() * 100:.1f}')
    else:
        sheet(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None)
