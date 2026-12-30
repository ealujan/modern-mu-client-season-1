"""The example skin's skill icons: three atlases and the shade under a key's number.

    python atlas-habilidades.py <paintings folder> <skin folder>    (Pillow and numpy)

The paintings are 320 x 448 PNGs, one a skill: habilidad-NN.png by skill number and orden-120.png to orden-123.png by
order. An open image model painted them for this skin, FLUX.2 klein 4B (Black Forest Labs, Apache License 2.0), from a
description of what each skill does, and none of them traces the game's icons. The pets' (49, 62, 76 and the four orders)
were painted beside a picture of the game's own model of the pet, so that they look like it. The paintings are not in the
repository; their atlases are.

Each painting gets the common gold finish, the size of a cell (80 x 112, 4 pixels a dp) and its place, eight cells a
row. A cell without a painting is transparent, and its number is printed. Every cell is built again from the folder, so the
script writes nothing when the folder has no painting or has a file that no cell is named for. The same input gives the
same bytes.
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

CELL = (80, 112)
COLUMNS = 8
# The finish: the painting's light on a ramp from dark brown to pale gold, half mixed with the painting.
RAMP = [
    (0, (10, 6, 5)),
    (0.14, (38, 20, 11)),
    (0.32, (104, 56, 18)),
    (0.52, (190, 118, 32)),
    (0.72, (240, 184, 72)),
    (0.88, (255, 226, 146)),
    (1, (255, 250, 228)),
]
MIX = 0.5
# A skill that shares another's painting.
SHARED = {66: 60}


def skill_painting(skill):
    return f"habilidad-{SHARED.get(skill, skill):02d}.png"


# Each atlas: its file, its rows and the painting of each of its cells, in order.
ATLASES = [
    ("habilidades.png", 7, [skill_painting(skill) for skill in range(1, 57)]),
    ("habilidades-2.png", 3, [skill_painting(skill) for skill in range(57, 81)]),
    (
        "habilidades-ordenes.png",
        1,
        [f"orden-{order}.png" for order in range(120, 124)] + [skill_painting(76)],
    ),
]


def finish(path):
    image = np.asarray(Image.open(path).convert("RGB")).astype(np.float32)
    light = image @ np.array([0.30, 0.56, 0.14], np.float32)
    low, high = np.percentile(light, (1, 99.6))
    light = np.clip((light - low) / max(high - low, 1), 0, 1) * 255
    stops = [stop for stop, _ in RAMP]
    ramp = np.stack(
        [np.interp(np.linspace(0, 1, 256), stops, [color[i] for _, color in RAMP]) for i in range(3)], 1
    )
    mixed = image * (1 - MIX) + ramp[light.astype(np.uint8)] * MIX
    gold = Image.fromarray(np.clip(mixed, 0, 255).astype(np.uint8))
    return gold.resize(CELL, Image.LANCZOS).filter(ImageFilter.UnsharpMask(1.0, 70, 0))


def atlas(paintings, rows, names):
    sheet = Image.new("RGBA", (COLUMNS * CELL[0], rows * CELL[1]), (0, 0, 0, 0))
    for cell, name in enumerate(names):
        if (paintings / name).is_file():
            place = (cell % COLUMNS * CELL[0], cell // COLUMNS * CELL[1])
            sheet.paste(finish(paintings / name).convert("RGBA"), place)
    return sheet


def check(paintings):
    """Stops before anything is written: a wrong folder or a wrong name would only leave empty cells."""
    wanted = {name for _, _, names in ATLASES for name in names}
    found = {path.name for path in paintings.iterdir() if not path.name.startswith(".")}
    if unknown := sorted(found - wanted):
        sys.exit(f"no cell is named {', '.join(unknown)}")
    if not found:
        sys.exit(f"no painting in {paintings}")


def key_shade():
    """CSS radial-gradient(circle at 18% 82%, rgba(6,5,4,.92) 0 30%, rgba(6,5,4,0) 72%) in a box of 16 x 14 dp."""
    width, height = 64, 56
    x = np.arange(width) + 0.5
    y = np.arange(height)[:, None] + 0.5
    center_x, center_y = 0.18 * width, 0.82 * height
    # The gradient's length: to the farthest corner.
    ray = np.hypot(max(center_x, width - center_x), max(center_y, height - center_y))
    alpha = np.interp(np.hypot(x - center_x, y - center_y) / ray, [0.30, 0.72], [0.92, 0])
    pixels = np.zeros((height, width, 4), np.uint8)
    pixels[..., :3] = (6, 5, 4)
    pixels[..., 3] = np.round(alpha * 255).astype(np.uint8)
    return Image.fromarray(pixels, "RGBA")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    paintings, skin = Path(sys.argv[1]), Path(sys.argv[2])
    check(paintings)
    for file, rows, names in ATLASES:
        atlas(paintings, rows, names).save(skin / file, optimize=True)
        empty = [str(cell) for cell, name in enumerate(names) if not (paintings / name).is_file()]
        print(f"{file}: {len(names) - len(empty)} of {len(names)} cells painted; empty: {', '.join(empty) or 'none'}")
    key_shade().save(skin / "sombra-tecla.png", optimize=True)


if __name__ == "__main__":
    main()
