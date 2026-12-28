"""The example skin's mouse cursor: composes cursor.png, the sheet of its 18 pictures, from the painted pieces.

    python cursor.py <skin folder> [<folder for each picture apart>]    (Pillow, numpy and scipy)
    python cursor.py --cut <painting> <piece>

The pieces are in cursor/, beside this file: each a painting of one object on a white ground (FLUX.2 klein 4B),
upright, lit from the upper left, cut from its ground by --cut and brought down to PIECE pixels. The ring was painted
with two bars; one was taken out by hand. The script turns each piece, puts the gold edge on those that have little
gold and the dark soft edge and the shadow under all, and leaves the point at HOT, HOT dp of its CELL, where cursor.rcss
expects it. The same pieces give the same bytes.
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, label, sum_labels

CELL, HOT = 32, 7  # dp
SCALE, FINE = 4, 16  # pixels a dp: the sheet's, and the ones that a picture is composed at
PIECE = 192
EDGE = 0.5  # dp
SHEET = [
    ["normal", "apretado", "no-mover", "recoger", "atacar", "atacar-asedio"],
    ["hablar0", "hablar1", "hablar2", "hablar3", "hablar4", "hablar5"],
    ["apoyarse", "sentarse", "comandos", "reparar", "reparar-girado", "reparar-derecho"],
]
PIECES = Path(__file__).with_name("cursor")


def cut(painting, piece):
    """Takes the white ground out of a painting, with the grey shadow on it, and the ground's light off its edge."""
    pixels = np.asarray(Image.open(painting).convert("RGB")).astype(np.float32)
    # What is pale and has no colour is ground where it goes on into white, also inside a ring; elsewhere it is a glint.
    patches, count = label((pixels.min(2) > 135) & (np.ptp(pixels, 2) < 12))
    white = sum_labels(pixels.min(2) > 246, patches, range(1, count + 1))
    ground = np.isin(patches, 1 + np.flatnonzero(white > 60))
    # The outline's own pixel is half ground: it goes, and the next one gives its colour to the soft edge.
    depth = distance_transform_edt(~ground)
    alpha = gaussian_filter(np.clip(depth - 1, 0, 1).astype(np.float32), 0.7)
    nearest = distance_transform_edt(depth < 2.5, return_distances=False, return_indices=True)
    cutout = Image.fromarray(np.dstack([pixels[tuple(nearest)], alpha * 255]).round().astype(np.uint8), "RGBA")
    cutout = cutout.crop(cutout.getchannel("A").getbbox())
    ratio = PIECE / max(cutout.size)
    cutout.resize([round(side * ratio) for side in cutout.size], Image.LANCZOS).save(piece, optimize=True)


class Cell:
    """A picture's cell at FINE pixels a dp, where pieces are laid one over the other."""

    def __init__(self):
        self.image = Image.new("RGBA", (CELL * FINE, CELL * FINE))

    def lay(self, piece, size, angle=0.0, held=(0.0, 0.0), at=(0.0, 0.0)):
        """The piece `size` dp tall, turned `angle` degrees to the left about `held` (shares of its width and height),
        which lies `at` dp from the point."""
        scale = piece.height / (size * FINE)
        cos, sin = np.cos(np.radians(angle)) * scale, np.sin(np.radians(angle)) * scale
        x, y = ((HOT + side) * FINE for side in at)
        turned = (
            cos,
            -sin,
            held[0] * piece.width - cos * x + sin * y,
            sin,
            cos,
            held[1] * piece.height - sin * x - cos * y,
        )
        self.image.alpha_composite(piece.transform(self.image.size, Image.AFFINE, turned, Image.BICUBIC))

    def to_the_point(self):
        """Moves everything so that what is farthest up and to the left is on the point."""
        rows, columns = np.nonzero(np.asarray(self.image.getchannel("A")) > 127)
        tip = np.argmin(rows + columns)
        self.image = self.image.transform(
            self.image.size,
            Image.AFFINE,
            (1, 0, columns[tip] - HOT * FINE, 0, 1, rows[tip] - HOT * FINE),
            Image.NEAREST,
        )

    def done(self):
        """Over a soft dark edge and a shadow, at the sheet's size."""
        drawn = np.asarray(self.image.getchannel("A")).astype(np.float32) / 255
        away = distance_transform_edt(drawn < 0.5) / FINE
        edge = gaussian_filter(np.clip((EDGE - away) / 0.1 + 0.5, 0, 1), 0.2 * FINE) * 0.88
        shadow = np.roll(drawn, (round(0.85 * FINE), round(0.4 * FINE)), (0, 1))
        shadow = gaussian_filter(shadow, 0.7 * FINE) * 0.55
        under = np.zeros((*drawn.shape, 4), np.uint8)
        under[..., :3] = (6, 5, 4)
        under[..., 3] = np.round(np.maximum(edge, shadow) * 255)
        out = Image.fromarray(under, "RGBA")
        out.alpha_composite(self.image)
        return out.resize((CELL * SCALE, CELL * SCALE), Image.BOX)


def load(name):
    return Image.open(PIECES / f"{name}.png").convert("RGBA")


def smooth(start, end, value):
    share = np.clip((value - start) / (end - start), 0, 1)
    return share * share * (3 - 2 * share)


def golden(pixels):
    """1 where a pixel is gold; 0 where it is steel, leather or wood."""
    return np.clip((pixels[..., 0] - pixels[..., 2]) / 60 - 0.4, 0, 1)


def lit(picture, by):
    """The gold of a piece takes `by` more light (less, below 0)."""
    pixels = as_floats(picture)
    pixels[..., :3] = np.clip(pixels[..., :3] * (1 + by * golden(pixels)[..., None]), 0, 255)
    return as_picture(pixels)


def as_floats(picture):
    return np.array(picture).astype(np.float32)


def as_picture(pixels):
    return Image.fromarray(pixels.round().astype(np.uint8), "RGBA")


def edged(pixels, width, where=1.0):
    """The outline of a piece in the gold of the others' edges, `width` pixels wide: light where it looks up and to the
    left, and deep at the other side. What is gold already stays."""
    solid = pixels[..., 3] > 127
    depth = distance_transform_edt(solid)
    down, right = np.gradient(gaussian_filter(solid.astype(np.float32), 4))
    towards = (down + right) / np.maximum(np.hypot(down, right), 1e-6) / np.sqrt(2)
    middle = np.exp(-(((depth / width - 0.45) / 0.35) ** 2)) * (0.62 + 0.38 * towards)
    gold = np.array([120, 72, 26]) + middle[..., None] * np.array([135, 146, 110])
    share = (np.clip(width - depth, 0, 1) * where * (1 - golden(pixels)))[..., None]
    return np.dstack([pixels[..., :3] * (1 - share) + gold * share, pixels[..., 3]])


def gilded(name, width):
    return as_picture(edged(as_floats(load(name)), width))


# The speech plate, in pixels of its piece: the middle of its round, its radius and its face's, and its three beads.
MIDDLE, PLATE, FACE = (96.5, 94), 95, 78
BEADS, BEAD = [(61.7, 88.3), (97.3, 88.3), (133.0, 88.3)], 10
TAIL_GOLD = 8


def far(side, x, y):
    """How far each pixel of a square is from (x, y)."""
    rows, columns = np.mgrid[0:side, 0:side] + 0.5
    return np.hypot(columns - x, rows - y)


def plate():
    """The speech plate without its beads, in a square with its middle at the middle, and its tail up and to the left.

    The tail and the rim where it was come from the painting turned a quarter; the rest keeps the light where every
    piece has it. The tail takes the rim's gold, or its point would be lost on a dark ground."""
    painted = as_floats(load("hablar"))
    for x, y in BEADS:
        rows = slice(round(y) - BEAD - 4, round(y) + BEAD + 5)
        left, right = round(x) - BEAD - 4, round(x) + BEAD + 4
        share = np.linspace(0, 1, right - left)[None, :, None]
        painted[rows, left:right] = painted[rows, left - 1, None] * (1 - share) + painted[rows, right, None] * share
    half = PLATE + 9
    square = np.zeros((2 * half, 2 * half, 4), np.float32)
    left, top = round(half - MIDDLE[0]), round(half - MIDDLE[1])
    square[top : top + painted.shape[0], left : left + painted.shape[1]] = painted
    rows, columns = np.mgrid[0 : 2 * half, 0 : 2 * half] + 0.5 - half
    away = np.maximum(np.hypot(rows, columns), 1)
    # The two corners at the left: whole up to 22 degrees from their diagonals, and gone at 40.
    corner = smooth(np.cos(np.radians(40)), np.cos(np.radians(22)), (np.abs(rows) - columns) / away / np.sqrt(2))
    share = corner * smooth(FACE, FACE + 6, away)
    turned = np.rot90(square, -1)
    turned = np.where((rows < 0)[..., None], as_floats(lit(as_picture(turned), 0.6)), turned)
    out = square * (1 - share[..., None]) + turned * share[..., None]
    return edged(out, TAIL_GOLD, share * (rows < 0) * smooth(PLATE - 14, PLATE - 11, away))


def bead():
    x, y = (round(side) for side in BEADS[1])
    around = BEAD + 2
    cutout = load("hablar").crop((x - around, y - around, x + around, y + around))
    cutout.putalpha(Image.fromarray(np.uint8(np.clip(BEAD + 0.5 - far(2 * around, around, around), 0, 1) * 255)))
    return cutout


def talk(frame):
    """The speech plate, whose three beads light in turn."""
    out = as_picture(plate())
    # How lit a bead is, by how many frames ago of the six its turn was.
    shines = {0: 1.0, 1: 0.6, 5: 0.3}
    for index in range(3):
        shine = shines.get((frame - 2 * index) % 6, 0.0)
        x, y = out.width / 2 + 43 * (index - 1), out.height / 2
        glow = np.zeros((out.height, out.width, 4), np.float32) + (255, 176, 60, 0)
        glow[..., 3] = np.exp(-((far(out.width, x, y) / 24) ** 2)) * 150 * shine
        out.alpha_composite(as_picture(glow))
        one = lit(bead(), 1.1 * shine - 0.45 * (1 - shine))
        side = round(one.width * (1.35 + 0.2 * shine))
        out.alpha_composite(one.resize((side, side), Image.LANCZOS), (round(x - side / 2), round(y - side / 2)))
    cell = Cell()
    cell.lay(out, 17.6)
    cell.to_the_point()
    return cell


def pointer(size=16.2, light=0.0):
    cell = Cell()
    cell.lay(lit(load("puntero"), light), size, 28, (0.5, 0))
    cell.to_the_point()
    return cell


def pressed():
    """The pointer goes in, and its gold lights."""
    return pointer(14.4, 0.45)


def weapon(name, size):
    cell = Cell()
    cell.lay(load(name), size, 45, (0.5, 0))
    cell.to_the_point()
    return cell


def no_move():
    """The pointer, and beside it the barred ring, all gold: at this size its steel would be lost."""
    cell = pointer(15)
    cell.lay(lit(gilded("prohibido", 20), 0.25), 9, 0, (0.5, 0.5), (13.2, 12.2))
    return cell


def alone(name, size, angle=0.0):
    """A piece without a point: its first corner is on it."""
    cell = Cell()
    cell.lay(gilded(name, 5), size, angle, (0.5, 0.5), (8, 8))
    cell.to_the_point()
    return cell


# The middle of the hammer's face and the end of its handle, in shares of its piece; and the degrees that it is turned
# to the left at rest, at the blow and raised.
STRIKES, GRIP = (0.02, 0.155), (0.52, 0.9)
REST, BLOW, RAISED = 18, 24, -12


def hammer(angle, light=0.0, size=18.0):
    """The hammer's face on the point at rest and at the blow; raised, it turns about its grip, away from the point."""
    painted = lit(load("reparar"), light)
    cell = Cell()
    if angle != RAISED:
        cell.lay(painted, size, angle, STRIKES)
        return cell
    wide, high = (GRIP[0] - STRIKES[0]) * size * painted.width / painted.height, (GRIP[1] - STRIKES[1]) * size
    turn = np.radians(REST)
    grip = wide * np.cos(turn) + high * np.sin(turn), high * np.cos(turn) - wide * np.sin(turn)
    cell.lay(painted, size, angle, GRIP, grip)
    return cell


PICTURES = {
    "normal": pointer,
    "apretado": pressed,
    "no-mover": no_move,
    "recoger": lambda: alone("recoger", 16, 14),
    "apoyarse": lambda: alone("columna", 18),
    "sentarse": lambda: alone("banco", 14),
    "comandos": lambda: alone("peon", 18),
    "atacar": lambda: weapon("atacar", 23.5),
    "atacar-asedio": lambda: weapon("hacha", 22.5),
    "reparar": lambda: hammer(REST),
    "reparar-girado": lambda: hammer(BLOW, 0.35),
    "reparar-derecho": lambda: hammer(RAISED),
} | {f"hablar{frame}": (lambda frame=frame: talk(frame)) for frame in range(6)}


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "--cut":
        cut(sys.argv[2], sys.argv[3])
        return
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    side = CELL * SCALE
    sheet = Image.new("RGBA", (side * len(SHEET[0]), side * len(SHEET)))
    for row, names in enumerate(SHEET):
        for column, name in enumerate(names):
            picture = PICTURES[name]().done()
            sheet.paste(picture, (column * side, row * side))
            if len(sys.argv) == 3:
                picture.save(Path(sys.argv[2]) / f"{name}.png")
    sheet.save(Path(sys.argv[1]) / "cursor.png", optimize=True)


if __name__ == "__main__":
    main()
