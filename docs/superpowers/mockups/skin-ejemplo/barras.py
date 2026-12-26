"""The example skin's gauges and menu icons: the pictures that are made from other pictures.

    python barras.py <skin folder> [<unshaded pieces folder>]    (Pillow and numpy)

From the skin's own pictures, every time: barras-adornos.png and ag-adornos.png, the ring and the claws cut out of the
two frames (they are drawn over a hovered gauge's line), and menu-*-dorado.png, the lighter menu icons of a hovered or
open button. So after a change of a frame or of an icon, run it with the skin folder alone.

With a folder of unshaded relleno-*.png and filo.png (4 pixels a dp, 9.5 dp tall), also those: it bakes into their rows
the shadow that the mockup's trough casts over a fill (CSS inset 0 1.5px 2px rgba(0,0,0,.7)), places the rows as the
approved picture had them and makes every column of a fill equal. The unshaded pieces are not in the repository. The same
input gives the same bytes.
"""

import sys
from math import erf, sqrt
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw

# Pixels a dp, and the mockup's shadow: how far down, its blur's deviation and its black's opacity.
SCALE = 4
DOWN, DEVIATION, BLACK = 1.5, 1.0, 0.7
# How each picture sat in the approved one, fitted to it row by row at 1920 x 1080: how much of its height, how far down
# (dp) and how far down the trough's shadow. The mockup squeezed life and mana into a shorter box and put each gauge on
# whole pixels of its own. A positive second or third value moves down. Fitted against the approved mockup's picture of
# the bar (not in the repository) at columns 60-95 dp (life, mana) and 380-410 dp (AG): every row inside the troughs within
# 6 levels of 255.
PLACED = {
    "relleno-vida": (0.95, 0.5, 0.5),
    "relleno-veneno": (0.95, 0.5, 0.5),
    "relleno-mana": (0.95, 0, 0.0625),
    "relleno-ag": (1, -0.3125, -0.5),
    "filo": (1, 0, 0),
}
# What each frame keeps over the hovered line: columns (from, to) of the PNG and a circle (x, y, radius).
ORNAMENTS = {
    "barras": ([(760, 832)], (74.5, 77.5, 64)),
    "ag": ([(0, 64), (456, 520)], None),
}
ICONS = ["grupo", "personaje", "inventario", "comandos"]
# A lit icon: this far from its own colour to the pale gold.
LIT_GOLD, LIT_MIX = (255, 240, 184), 0.75


def below(y):
    """The normal distribution up to y, with the shadow's deviation."""
    return 0.5 * (1 + erf(y / (DEVIATION * sqrt(2))))


def shaded(path, height_kept, down, shadow_down):
    """The picture placed as in PLACED, its first and last rows filling what that leaves, under the shadow."""
    pixels = np.array(Image.open(path).convert("RGBA"))
    y = (np.arange(pixels.shape[0]) + 0.5) / SCALE
    taken = (y - down) / height_kept
    out = pixels.copy()
    for column in range(pixels.shape[1]):
        for channel in range(4):
            out[:, column, channel] = np.round(np.interp(taken, y, pixels[:, column, channel]))
    bottom = pixels.shape[0] / SCALE + DOWN
    light = [1 - BLACK * (1 - below(at - DOWN) * below(bottom - at)) for at in y - shadow_down]
    out[..., :3] = np.round(out[..., :3] * np.array(light)[:, None, None])
    return Image.fromarray(out, "RGBA")


def fill(path, placed):
    out = np.array(shaded(path, *placed))
    out[:] = out[:, out.shape[1] // 2 : out.shape[1] // 2 + 1]
    return Image.fromarray(out, "RGBA").convert("RGB")


def ornaments(frame, columns, circle):
    fine = 8
    mask = Image.new("L", (frame.width * fine, frame.height * fine), 0)
    draw = ImageDraw.Draw(mask)
    for left, right in columns:
        draw.rectangle((left * fine, 0, right * fine - 1, mask.height), fill=255)
    if circle:
        x, y, radius = circle
        draw.ellipse([(at * fine) for at in (x - radius, y - radius, x + radius, y + radius)], fill=255)
    mask = mask.resize(frame.size, Image.LANCZOS)
    cut = frame.copy()
    cut.putalpha(ImageChops.multiply(frame.getchannel("A"), mask))
    out = Image.new("RGBA", frame.size, (0, 0, 0, 0))
    out.paste(cut, (0, 0), cut.getchannel("A").point(lambda alpha: 255 if alpha else 0))
    return out


def lit(icon):
    pixels = np.array(icon).astype(np.float32)
    pixels[..., :3] += (np.array(LIT_GOLD, np.float32) - pixels[..., :3]) * LIT_MIX
    return Image.fromarray(np.round(pixels).astype(np.uint8), "RGBA")


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    skin = Path(sys.argv[1])
    for name, (columns, circle) in ORNAMENTS.items():
        frame = Image.open(skin / f"{name}-marco.png").convert("RGBA")
        ornaments(frame, columns, circle).save(skin / f"{name}-adornos.png")
    for name in ICONS:
        lit(Image.open(skin / f"menu-{name}.png").convert("RGBA")).save(skin / f"menu-{name}-dorado.png")
    if len(sys.argv) == 3:
        pieces = Path(sys.argv[2])
        for name, placed in PLACED.items():
            picture = shaded(pieces / "filo.png", *placed) if name == "filo" else fill(pieces / f"{name}.png", placed)
            picture.save(skin / f"{name}.png")


if __name__ == "__main__":
    main()
