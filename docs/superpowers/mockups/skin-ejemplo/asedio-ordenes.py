"""asedio-ordenes.py: writes the example skin's asedio-ordenes.png, the siege commander's three orders.

Three cells of 48 x 48, four pixels a dp: the crossed swords (attack), the shield (defend) and the flag (wait), solid, in
the skin's gold, lit from above, with a dark edge that keeps them apart from the map. The game multiplies them by its
tint, which makes a new order flash.
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

SKIN = Path(__file__).resolve().parents[4] / "Client/assets/Interface/skins/ejemplo"
CELL = 48
OVER = 8
TOP = (250, 224, 158)
BOTTOM = (196, 146, 66)
DARK = (10, 9, 8)

Points = list[tuple[float, float]]


def turned(points: Points, mirror: bool) -> Points:
    # A quarter of a turn between the two swords: each leans 45 degrees around the cell's middle.
    lean = 0.70710678
    out = []
    for x, y in points:
        dx, dy = x - 24, y - 24
        rx, ry = (dx - dy) * lean, (dx + dy) * lean
        out.append((24 - rx if mirror else 24 + rx, 24 + ry))
    return out


def swords(draw: ImageDraw.ImageDraw) -> None:
    blade: Points = [(24, 1), (27.4, 6), (27.4, 31), (20.6, 31), (20.6, 6)]
    guard: Points = [(16, 31), (32, 31), (32, 35), (16, 35)]
    grip: Points = [(22, 35), (26, 35), (26, 44), (22, 44)]
    for mirror in (False, True):
        for part in (blade, guard, grip):
            draw.polygon([(x * OVER, y * OVER) for x, y in turned(part, mirror)], fill=255)


def shield(draw: ImageDraw.ImageDraw) -> None:
    half: Points = [(24, 4), (32, 8), (41, 9), (41, 22), (39, 30), (33, 38), (24, 44)]
    outline = half + [(48 - x, y) for x, y in reversed(half)]
    draw.polygon([(x * OVER, y * OVER) for x, y in outline], fill=255)
    # The groove down its middle.
    draw.rectangle([23 * OVER, 11 * OVER, 25 * OVER, 37 * OVER], fill=0)


def flag(draw: ImageDraw.ImageDraw) -> None:
    draw.rectangle([10 * OVER, 4 * OVER, 14 * OVER, 45 * OVER], fill=255)
    cloth: Points = [(16, 6), (41, 6), (35, 15), (41, 24), (16, 24)]
    draw.polygon([(x * OVER, y * OVER) for x, y in cloth], fill=255)


def painted(shape: Image.Image) -> Image.Image:
    small = shape.resize((CELL, CELL), Image.Resampling.BOX)
    gold = Image.new("RGBA", (CELL, CELL))
    for y in range(CELL):
        part = y / (CELL - 1)
        colour = tuple(round(a + (b - a) * part) for a, b in zip(TOP, BOTTOM, strict=True))
        gold.paste((*colour, 255), (0, y, CELL, y + 1))
    edge = small.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.GaussianBlur(0.7))
    # The empty pixels are dark too: the card mixes them with the edge's.
    cell = Image.new("RGBA", (CELL, CELL), (*DARK, 0))
    cell.putalpha(edge)
    cell.alpha_composite(Image.composite(gold, Image.new("RGBA", (CELL, CELL)), small))
    return cell


def main() -> None:
    sheet = Image.new("RGBA", (CELL * 3, CELL), (*DARK, 0))
    for index, draw_it in enumerate((swords, shield, flag)):
        shape = Image.new("L", (CELL * OVER, CELL * OVER), 0)
        draw_it(ImageDraw.Draw(shape))
        sheet.paste(painted(shape), (CELL * index, 0))
    sheet.save(SKIN / "asedio-ordenes.png", optimize=True)


if __name__ == "__main__":
    main()
