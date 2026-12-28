"""The example skin's mouse cursor: draws cursor.png, the sheet of its 18 pictures.

    python cursor.py <skin folder> [<folder for each picture apart>]    (Pillow, numpy and scipy)

No picture is an input: every piece is an outline written here. A piece's height grows from its outline inwards (a
facet, a bevel or a round edge), the height gives each point its slope, and the slope takes its light from one lamp at
the top left, on gold, steel, wood or an ember. The pieces are laid one over the other, each with its dark contour and
its shadow, at FINE points a dp, and brought down to SCALE pixels a dp. The same script gives the same bytes.

The family is one smith's work, and one ember lives in it: red in the blade at rest, white while the button is down, out
where the hero cannot go, and in the edge of the weapons that attack. Lengths are dp from the click's point, x to the
right and y down. The point is HOT dp from the corner of each CELL; cursor.rcss places it on the mouse.
"""

import sys
from math import cos, radians, sin
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter

CELL, HOT = 32, 7
FINE, SCALE = 24, 4
GAMMA = 2.2
SHEET = [
    ["normal", "apretado", "no-mover", "recoger", "atacar", "atacar-asedio"],
    ["hablar0", "hablar1", "hablar2", "hablar3", "hablar4", "hablar5"],
    ["apoyarse", "sentarse", "comandos", "reparar", "reparar-girado", "reparar-derecho"],
]
LIGHT = np.array([-0.52, -0.70, 0.62]) / np.linalg.norm([-0.52, -0.70, 0.62])


def linear(color):
    return np.array([int(color[at : at + 2], 16) / 255 for at in (0, 2, 4)], np.float32) ** GAMMA


def ramp(*stops):
    """A material: its color, in linear light, for each brightness from 0 to 1."""
    at = np.array([stop for stop, _ in stops], np.float32)
    colors = np.stack([linear(color) for _, color in stops])
    return lambda t: np.stack([np.interp(t, at, colors[:, one]) for one in range(3)], -1).astype(np.float32)


GOLD = ramp((0, "1c0f04"), (0.18, "4a2c0c"), (0.38, "9a6620"), (0.58, "dba443"), (0.78, "ffdf8e"), (1, "fffbe6"))
STEEL = ramp((0, "06070a"), (0.2, "14171d"), (0.42, "2c323c"), (0.62, "5a6472"), (0.82, "a6b2c0"), (1, "f4f8fc"))
BRIGHT = ramp((0, "14171d"), (0.2, "333a45"), (0.42, "6b7684"), (0.62, "a5b0bd"), (0.82, "dfe6ec"), (1, "ffffff"))
WOOD = ramp((0, "120803"), (0.2, "2f170a"), (0.42, "5e3315"), (0.62, "96592a"), (0.82, "d19a5c"), (1, "ffe6bd"))
EMBER = ramp((0, "1d0301"), (0.2, "5a0b04"), (0.42, "b3210a"), (0.62, "f0561a"), (0.8, "ffa63e"), (1, "fff3c0"))
AMBER = ramp((0, "2a0e02"), (0.2, "6b2a05"), (0.42, "bd5a0c"), (0.62, "f29a25"), (0.8, "ffd368"), (1, "fffbe0"))
ASHES = ramp((0, "0b0909"), (0.3, "2a1c1a"), (0.6, "5d3a33"), (0.85, "9a6f62"), (1, "e8d0c4"))


def dimmed(material, by):
    return lambda t: material(t * by)


def smooth(start, end, value):
    t = np.clip((value - start) / (end - start), 0, 1)
    return t * t * (3 - 2 * t)


# Outlines: lists of points.


class Axes:
    """Axes of a piece's own: `along` at `angle` degrees from the x, and `across` at its right."""

    def __init__(self, x, y, angle):
        self.x, self.y, self.cos, self.sin = x, y, cos(radians(angle)), sin(radians(angle))

    def at(self, along, across):
        return (
            self.x + along * self.cos - across * self.sin,
            self.y + along * self.sin + across * self.cos,
        )

    def line(self, points):
        return [self.at(*point) for point in points]


def both_sides(half):
    """A half outline, whose points are at the right of the axis, closed with its reflection."""
    return half + [(along, -across) for along, across in reversed(half) if across > 0]


def curve(start, pull, end, points=14):
    steps = np.linspace(0, 1, points)
    return [
        tuple((1 - u) ** 2 * start[axis] + 2 * u * (1 - u) * pull[axis] + u * u * end[axis] for axis in (0, 1))
        for u in steps
    ]


def arc(x, y, radius, start, end, points=40):
    return [(x + radius * cos(radians(a)), y + radius * sin(radians(a))) for a in np.linspace(start, end, points)]


def circle(x, y, radius):
    return arc(x, y, radius, 0, 353, 52)


def rounded(left, top, right, bottom, radius):
    return (
        arc(left + radius, top + radius, radius, 180, 270, 8)
        + arc(right - radius, top + radius, radius, 270, 360, 8)
        + arc(right - radius, bottom - radius, radius, 0, 90, 8)
        + arc(left + radius, bottom - radius, radius, 90, 180, 8)
    )


def limb(start, end, first, last):
    """Two round ends of radius `first` and `last`, joined."""
    angle = np.degrees(np.arctan2(end[1] - start[1], end[0] - start[0]))
    return arc(*start, first, angle + 90, angle + 270, 12) + arc(*end, last, angle - 90, angle + 90, 12)


def horn(tip, pull, root, width):
    """A curved claw, from its tip to the round root it grows from."""
    spine = np.array(curve(tip, pull, root, 20))
    ahead = np.gradient(spine, axis=0)
    ahead /= np.linalg.norm(ahead, axis=1)[:, None]
    side = np.stack([-ahead[:, 1], ahead[:, 0]], 1) * (width * np.linspace(0, 1, 20) ** 0.62)[:, None]
    end = np.degrees(np.arctan2(*ahead[-1][::-1]))
    left, right = [tuple(p) for p in spine + side], [tuple(p) for p in spine - side]
    return left[:0:-1] + [tuple(tip)] + right[1:] + arc(*root, width, end - 90, end + 90, 10)


# How steep a piece is at each distance from its outline.


def chisel(depth, slope, _):
    return np.full_like(depth, slope)


def dome(depth, slope, width):
    u = np.clip(1 - depth / width, 0, 0.96)
    return slope * u / np.sqrt(1 - u * u)


def bevel(depth, slope, width):
    return slope * smooth(width * 1.06, width * 0.94, depth)


def lip(depth, slope, width):
    return np.where(depth < width * 0.55, slope, -slope * 0.8)


class Forge:
    """A cell where pieces are laid, `size` times as large as they are written."""

    def __init__(self, size=1.0):
        self.unit = FINE * size
        side = CELL * FINE
        at = ((np.arange(side, dtype=np.float32) + 0.5) / FINE - HOT) / size
        self.x, self.y = np.meshgrid(at, at)
        self.color = np.zeros((side, side, 3), np.float32)
        self.alpha = np.zeros((side, side), np.float32)

    def depth(self, outlines):
        """How far inside the outlines each point is (negative outside), and the way in from the nearest one."""
        nearest = np.full(self.alpha.shape, 1e9, np.float32)
        in_x, in_y = np.zeros_like(nearest), np.zeros_like(nearest)
        inside = np.zeros(self.alpha.shape, bool)
        for outline in outlines:
            for (x0, y0), (x1, y1) in zip(outline, outline[1:] + outline[:1], strict=True):
                along_x, along_y = x1 - x0, y1 - y0
                squared = along_x * along_x + along_y * along_y
                if squared < 1e-12:
                    continue
                from_x, from_y = self.x - x0, self.y - y0
                u = np.clip((from_x * along_x + from_y * along_y) / squared, 0, 1)
                off_x, off_y = from_x - u * along_x, from_y - u * along_y
                distance = off_x * off_x + off_y * off_y
                closer = distance < nearest
                nearest = np.where(closer, distance, nearest)
                in_x, in_y = np.where(closer, off_x, in_x), np.where(closer, off_y, in_y)
                if y0 != y1:
                    level = (y0 > self.y) != (y1 > self.y)
                    inside ^= level & (self.x < along_x * (self.y - y0) / along_y + x0)
        distance = np.sqrt(nearest)
        sign = np.where(inside, 1, -1)
        scale = sign / np.maximum(distance, 1e-6)
        return distance * sign, in_x * scale, in_y * scale

    def lay(self, color, cover):
        by = cover[..., None]
        self.color = color * by + self.color * (1 - by)
        self.alpha = cover + self.alpha * (1 - cover)

    def lay_under(self, color, cover):
        by = cover * (1 - self.alpha)
        self.color = self.color + color * by[..., None]
        self.alpha = self.alpha + by

    def shadow(self, cover, right, down, blur, dark):
        moved = np.roll(cover, (int(down * self.unit), int(right * self.unit)), (0, 1))
        return gaussian_filter(moved, blur * self.unit) * dark

    def lit(self, slope, in_x, in_y, material, lift, contrast):
        """The material where the lamp, the sky over it and the warm floor reach a slope."""
        up = 1 / np.sqrt(slope * slope * (in_x * in_x + in_y * in_y) + 1)
        n_x, n_y = -slope * in_x * up, -slope * in_y * up
        r_x, r_y, r_z = 2 * up * n_x, 2 * up * n_y, 2 * up * up - 1
        sky = smooth(-0.75, 0.95, -(0.42 * r_x + 0.86 * r_y))
        horizon = np.exp(-(((r_y - 0.28) / 0.20) ** 2))
        floor = smooth(0.45, 1.0, r_y)
        lamp = np.clip(n_x * LIGHT[0] + n_y * LIGHT[1] + up * LIGHT[2], 0, 1)
        glint = np.clip(r_x * LIGHT[0] + r_y * LIGHT[1] + r_z * LIGHT[2], 0, 1) ** 26
        t = 0.10 + 0.42 * sky + 0.34 * lamp - 0.20 * horizon + 0.20 * floor + 0.55 * glint
        return material(np.clip(0.46 + (t - 0.46) * contrast + lift, 0, 1))

    def piece(self, outlines, material, shape=dome, width=1.0, slope=0.9, lift=0.0, contrast=1.0, rim=0.0, gold=GOLD,
              edge=0.34, tone=None, shades=True):
        """A solid piece over the others. `rim`: the width of its lip, of `gold`. `tone` paints over its colors."""
        if not isinstance(outlines[0], list):
            outlines = [outlines]
        depth, in_x, in_y = self.depth(outlines)
        soft = 0.5 / FINE
        cover = smooth(-soft, soft, depth)
        if shades:
            self.color *= (1 - self.shadow(cover, 0.35, 0.55, 0.5, 0.55))[..., None]
        if edge:
            self.color *= (1 - 0.93 * smooth(-edge - 0.12, -edge + 0.12, depth))[..., None]
        color = self.lit(shape(np.maximum(depth - rim, 0), slope, width), in_x, in_y, material, lift, contrast)
        if rim:
            around = self.lit(lip(depth, 1.15, rim), in_x, in_y, gold, 0.04, 1.0)
            inner = smooth(rim - 2 * soft, rim + 2 * soft, depth)[..., None]
            groove = 1 - 0.55 * np.exp(-(((depth - rim) / 0.16) ** 2))
            color = (around * (1 - inner) + color * inner) * groove[..., None]
        if tone is not None:
            color = tone(depth, color)
        self.lay(color, cover)

    def stone(self, x, y, radius, material=EMBER, power=1.0, seat=False):
        """A polished stone with its light inside, in a gold seat or alone."""
        if seat:
            self.piece(circle(x, y, radius + 0.55), GOLD, lip, 1.1, 1.2, edge=0.3)
        far = np.hypot(self.x - x, self.y - y) / radius
        soft = 0.5 / FINE / radius
        # The light gathers opposite the lamp, and the lamp's glint is on its side.
        deep = np.hypot(self.x - x - 0.22 * radius, self.y - y - 0.32 * radius) / radius
        t = (0.16 + 0.72 * smooth(1.15, 0.05, deep)) * power + 0.10 - 0.30 * smooth(0.72, 1.0, far)
        glint = np.sqrt((self.x - x + 0.36 * radius) ** 2 * 1.1 + (self.y - y + 0.40 * radius) ** 2) / radius
        shine = smooth(0.34, 0.12, glint)[..., None]
        color = material(np.clip(t, 0, 1)) * (1 - shine) + shine * np.array([1, 0.97, 0.9], np.float32)
        self.lay(color, smooth(1 + soft, 1 - soft, far))

    def glow(self, x, y, radius, color, blur, strength):
        """What a light at (x, y) puts on the pieces laid so far."""
        source = (np.hypot(self.x - x, self.y - y) < radius).astype(np.float32)
        light = np.clip(gaussian_filter(source, blur * self.unit) * strength, 0, 1)[..., None]
        self.color = self.color + linear(color) * light * (1 - 0.6 * self.color) * self.alpha[..., None]

    def done(self, glow=None, shadow=(0.55, 0.95, 0.85, 0.55)):
        """The dark contour that parts it from any ground, its glow (color, blur, strength) and its shadow."""
        solid = self.alpha > 0.5
        away = distance_transform_edt(~solid) / self.unit
        self.lay_under(np.array([0.006, 0.005, 0.004]), 0.92 * smooth(0.78, 0.46, away))
        if glow is not None:
            color, blur, strength = glow
            spread = gaussian_filter(solid.astype(np.float32), blur * self.unit) * strength
            self.lay_under(linear(color), np.clip(spread, 0, 1))
        self.lay_under(np.zeros(3), self.shadow(self.alpha, *shadow))
        return self

    def picture(self):
        by, side = FINE // SCALE, CELL * SCALE
        color = self.color.reshape(side, by, side, by, 3).mean((1, 3))
        alpha = self.alpha.reshape(side, by, side, by).mean((1, 3))[..., None]
        straight = np.where(alpha > 1e-4, color / np.maximum(alpha, 1e-4), 0)
        out = np.concatenate([np.clip(straight, 0, 1) ** (1 / GAMMA), alpha], -1)
        return Image.fromarray(np.round(out * 255).astype(np.uint8), "RGBA")


# The pieces of the family.

FIRE = "ff3a08"
BLADE = 51  # degrees


def blade(forge, length=1.0, width=1.0, stone=EMBER, power=1.0, gold=GOLD, steel=STEEL, lift=0.0):
    """The pointer: a short forged blade whose ember two claws hold, as they hold the bar's gems. Gives its place."""
    axes = Axes(0, 0, BLADE)

    def put(points):
        return axes.line([(along * length, across * width) for along, across in points])

    forge.piece(put(both_sides([(16.4, 0), (16.4, 1.15), (20.0, 0)])), gold, chisel)
    for side in (1, -1):
        outer = curve((12.0, side * 1.4), (13.0, side * 5.0), (17.9, side * 1.5))
        inner = curve((17.9, side * 1.5), (15.4, side * 3.1), (14.0, side * 1.2))
        forge.piece(put(outer + inner), gold, chisel, slope=1.0, edge=0.28)
    half = [(0, 0), (7.8, 3.25), (10.9, 4.9), (12.0, 2.3), (12.9, 1.5), (13.0, 0)]
    forge.piece(put(both_sides(half)), steel, chisel, slope=0.62, contrast=1.2, lift=lift, rim=0.92, gold=gold)
    place = axes.at(14.7 * length, 0)
    forge.stone(*place, 2.0 * length**0.5, stone, power)
    return place


def red_hot(depth, color):
    """An edge out of the fire: yellow at the outline, red inwards, then the piece's own color."""
    cool = smooth(0.25, 1.45, depth)[..., None]
    return color * cool + EMBER(np.clip(0.88 - 0.50 * depth / 1.3, 0, 1)) * (1 - cool)


# The pictures.


def normal():
    forge = Forge(1.1)
    blade(forge, 1.0, 1.05)
    return forge.done()


def pressed():
    """The blade goes in, close to its shadow, and the ember lights."""
    forge = Forge(1.1)
    x, y = blade(forge, 0.86, 1.02, power=1.35, lift=-0.05)
    forge.glow(x, y, 2.4, "ff7a22", 1.5, 1.25)
    return forge.done(("ff5a10", 0.9, 0.5), (0.25, 0.4, 0.5, 0.6))


def no_move():
    """The ember is out, behind a barred ring."""
    forge = Forge()
    blade(forge, 0.86, 0.9, ASHES, 0.25, dimmed(GOLD, 0.62), dimmed(STEEL, 0.8))
    x, y, radius, thick = 13.2, 13.4, 4.9, 1.9
    red = {"slope": 0.8, "lift": -0.02, "contrast": 0.8}
    forge.piece([circle(x, y, radius), circle(x, y, radius - thick)], EMBER, dome, thick / 2, **red)
    bar = rounded(-(radius - thick * 0.4), -thick * 0.42, radius - thick * 0.4, thick * 0.42, 0.3)
    forge.piece(Axes(x, y, 45).line(bar), EMBER, dome, thick * 0.42, edge=0.2, **red)
    return forge.done()


def pick_up():
    """A gauntlet whose claws close: its first claw is the point."""
    forge = Forge(0.9)
    fingers = [
        ((15.6, 8.6), (16.6, 4.2), (16.4, 0.6), (12.4, -1.2), 1.95),
        ((12.2, 8.2), (10.8, 3.2), (9.6, -0.8), (5.4, -1.9), 2.05),
        ((9.0, 10.8), (5.6, 6.2), (3.6, 3.0), (0.0, 0.0), 2.05),
        ((10.2, 15.8), (5.4, 14.8), (1.6, 13.8), (1.0, 9.2), 2.1),
    ]
    for knuckle, joint, bend, tip, width in fingers:
        forge.piece(horn(tip, bend, joint, width * 0.86), GOLD, dome, width * 0.86, 0.95)
        forge.piece(limb(knuckle, joint, width, width * 0.94), STEEL, dome, width, 0.95, lift=0.12)
    back = [(8.6, 9.6), (11.2, 7.2), (14.4, 6.9), (17.2, 8.6), (18.3, 11.8), (17.6, 15.6), (15.0, 17.6), (11.8, 17.2),
            (9.2, 14.6)]
    forge.piece(back, STEEL, chisel, slope=0.5, contrast=1.1, rim=0.95)
    forge.stone(13.4, 12.2, 2.05, seat=True)
    cuff = [(-0.9, -4.2), (1.4, -4.7), (3.4, -5.0), (3.4, 5.0), (1.4, 4.7), (-0.9, 4.2)]
    forge.piece(Axes(16.2, 16.4, 45).line(cuff), GOLD, dome, 2.1, 0.8)
    return forge.done()


HOT_STEEL = {"slope": 0.62, "contrast": 1.15, "lift": -0.06, "tone": red_hot}


def attack():
    forge = Forge(0.96)
    sword = Axes(0, 0, 47)
    forge.piece(sword.line(both_sides([(16.6, 0), (16.6, 0.95), (20.9, 0.85), (20.9, 0)])), STEEL, dome, 0.95)
    forge.stone(*sword.at(21.9, 0), 1.2, power=0.9, seat=True)
    forge.piece(sword.line(both_sides([(0, 0), (3.8, 1.95), (15.4, 2.25), (15.4, 0)])), BRIGHT, chisel, **HOT_STEEL)
    front = curve((13.0, 5.7), (15.4, 4.2), (14.9, 1.2)) + curve((14.9, -1.2), (15.4, -4.2), (13.0, -5.7))
    back = curve((14.6, -6.1), (17.5, -3.6), (17.3, 0)) + curve((17.3, 0), (17.5, 3.6), (14.6, 6.1))
    forge.piece(sword.line(front + back), GOLD, chisel)
    return forge.done((FIRE, 1.0, 0.9))


def siege():
    """The sword's heavy brother, for walls: a halberd."""
    forge = Forge(0.96)
    pole = Axes(0, 0, 47)
    forge.piece(pole.line(both_sides([(7, 0), (7, 1.0), (23.0, 1.0), (23.0, 0)])), STEEL, dome, 1.0)
    forge.piece(pole.line(both_sides([(21.4, 0), (21.4, 1.6), (24.2, 1.2), (25.2, 0)])), GOLD, chisel)
    axe = [(8.4, -1.0), (8.0, -3.6)] + curve((4.2, -6.6), (10.4, -9.6), (16.8, -6.6), 18) + [(13.6, -3.6), (13.2, -1.0)]
    beak = [(8.4, 1.0), (8.2, 3.0), (9.6, 7.2), (12.4, 3.4), (13.2, 1.0)]
    for head in (axe, beak, both_sides([(0, 0), (4.4, 2.0), (7.8, 1.3), (7.8, 0)])):
        forge.piece(pole.line(head), BRIGHT, chisel, **HOT_STEEL)
    forge.piece(pole.line(rounded(7.4, -1.9, 14.2, 1.9, 0.7)), GOLD, bevel, 1.1, 0.8)
    forge.stone(*pole.at(10.8, 0), 1.25)
    return forge.done((FIRE, 1.0, 0.9))


def talk(frame):
    """A speech plate whose tail is the point. Its three beads light in turn, each risen while it is lit."""
    forge = Forge(0.95)
    plate = curve((0, 0), (4.6, 3.4), (9.6, 3.4), 10) + [(15.4, 3.4)] + arc(15.2, 7.0, 3.6, 275, 360, 8)
    plate += arc(15.2, 11.4, 3.6, 0, 90, 8) + arc(6.2, 11.4, 3.6, 90, 180, 8)
    plate += curve((2.6, 8.4), (2.4, 4.6), (0, 0), 10)[:-1]
    forge.piece(plate, STEEL, bevel, 1.3, 0.55, lift=-0.08, rim=1.0)
    # By how many frames ago the bead lit, of the six: how much it shines and how high it is.
    shines, rises = {0: 1.0, 1: 0.6, 5: 0.3}, {0: 0.9, 1: 0.45, 5: 0.3}
    for bead, x in enumerate((6.6, 10.7, 14.8)):
        ago = (frame - 2 * bead) % 6
        shine, y, radius = shines.get(ago, 0.0), 9.6 - rises.get(ago, 0.0), 1.7
        if shine:
            forge.glow(x, y, radius * 1.05, "ff9a2a", 0.95, 1.5 * shine)

        def glowing(t, shine=shine):
            return GOLD(np.clip(0.80 * t - 0.04, 0, 1)) * (1 - shine) + AMBER(np.clip(t + 0.32, 0, 1)) * shine

        forge.piece(circle(x, y, radius), glowing, dome, radius, 0.95, edge=0.3)
    return forge.done()


# What stands beside a small blade: whom or what the click is for.


class Beside:
    """Points of a figure 22 high, placed at the right of the blade and under it."""

    def __init__(self, forge, x, y, size):
        self.forge, self.x, self.y, self.size = forge, x, y, size

    def at(self, x, y):
        return self.x + x * self.size, self.y + y * self.size

    def stone_block(self, points):
        self.forge.piece([self.at(*p) for p in points], STEEL, chisel, slope=0.5, contrast=1.1, rim=0.75)

    def person(self, limbs, head):
        """A gold figure: its limbs, the far ones first, and its head."""
        for start, end, first, last in limbs:
            outline = limb(self.at(*start), self.at(*end), first * self.size, last * self.size)
            self.forge.piece(outline, GOLD, dome, max(first, last) * self.size, 0.92, edge=0.28)
        self.forge.piece(circle(*self.at(*head), 2.3 * self.size), GOLD, dome, 2.3 * self.size, 0.95, edge=0.3)


def lean():
    forge = Forge()
    blade(forge, 0.6, 0.66)
    beside = Beside(forge, 5.0, 3.2, 0.86)
    beside.stone_block([(12.2, 1.0), (18.4, 1.0), (18.4, 3.6), (17.4, 4.6), (17.4, 17.4), (18.8, 18.6), (18.8, 21),
                        (11.8, 21), (11.8, 18.6), (13.2, 17.4), (13.2, 4.6), (12.2, 3.6)])
    legs = [((8.4, 13.4), (4.6, 20.0), 1.5, 1.25), ((8.9, 13.4), (8.8, 20.0), 1.5, 1.25)]
    beside.person(legs + [((11.0, 8.6), (8.8, 13.2), 2.15, 1.8)], (9.6, 4.4))
    return forge.done()


def sit():
    forge = Forge()
    blade(forge, 0.6, 0.66)
    beside = Beside(forge, 4.4, 3.2, 0.86)
    beside.stone_block([(9.2, 14.6), (19.0, 14.6), (19.0, 21), (9.2, 21)])
    legs = [((6.4, 13.2), (6.0, 20.0), 1.45, 1.25), ((13.0, 12.6), (6.6, 12.8), 1.75, 1.5)]
    beside.person(legs + [((13.4, 8.0), (13.4, 12.2), 2.15, 1.95)], (12.7, 3.7))
    return forge.done()


def commands():
    """The blade and a person: the player that a command is for."""
    forge = Forge()
    blade(forge, 0.74, 0.8)
    x, y = 14.2, 12.0
    left = [(x - 5.0, y + 8.4)] + curve((x - 5.0, y + 6.6), (x - 4.6, y + 2.6), (x, y + 2.6), 12)
    right = curve((x, y + 2.6), (x + 4.6, y + 2.6), (x + 5.0, y + 6.6), 12) + [(x + 5.0, y + 8.4)]
    forge.piece(left + right, GOLD, dome, 6.0)
    forge.piece(circle(x, y, 2.8), GOLD, dome, 2.8, 0.95)
    return forge.done()


# The hammer's handle, in degrees, at rest, at the blow and raised; its grip is GRIP from the face.
REST, BLOW, RAISED = 72, 66, 102
GRIP = (16.0, -4.3)


def hammer(forge, x, y, angle):
    """A hammer with the middle of its face, just out of the fire, at (x, y)."""
    axes = Axes(x, y, angle)

    def put(points):
        return axes.line([(along, -into) for along, into in points])

    def from_the_fire(depth, color):
        into = (forge.x - x) * axes.sin - (forge.y - y) * axes.cos
        cool = smooth(1.6, 3.0, into)[..., None]
        return color * cool + EMBER(np.clip(0.94 - 0.14 * into - 0.1 * np.clip(depth, 0, 1), 0, 1)) * (1 - cool)

    forge.piece(put([(1.6, 3.2), (1.6, 5.4), (16.4, 5.2), (16.4, 3.4)]), WOOD, dome, 1.0)
    forge.piece(put(rounded(13.2, 2.8, 17.6, 5.8, 1.0)), GOLD, dome, 1.3, 0.8)
    half = [(-3.0, 0), (-3.4, 0.6), (-3.4, 1.8), (-2.6, 2.6), (-2.7, 6.4), (-1.0, 10.4)]
    head = half + [(-along, into) for along, into in reversed(half)]
    forge.piece(put(head), BRIGHT, chisel, slope=0.6, contrast=1.15, lift=-0.08, tone=from_the_fire)
    forge.piece(put(rounded(-3.1, 2.9, 3.1, 5.8, 0.4)), GOLD, bevel, 0.8, 0.8)


def repair():
    forge = Forge(0.94)
    hammer(forge, 0, 0, REST)
    return forge.done(("ff5a10", 0.9, 0.35))


def blow():
    forge = Forge(0.94)
    hammer(forge, 0, 0, BLOW)
    for angle, length in ((200, 4.6), (245, 5.2), (160, 4.0), (110, 4.4), (290, 4.0)):
        spark = Axes(0, 0, angle).line(both_sides([(1.0, 0), (2.0, 0.55), (length, 0)]))
        forge.piece(spark, AMBER, chisel, slope=0.4, lift=0.35, edge=0, shades=False)
    return forge.done(("ff7a18", 1.0, 0.8))


def raised():
    """Turned about its grip, away from the point."""
    forge = Forge(0.94)
    grip, turned = Axes(0, 0, REST).at(*GRIP), Axes(0, 0, RAISED).at(*GRIP)
    hammer(forge, grip[0] - turned[0], grip[1] - turned[1], RAISED)
    return forge.done(("ff5a10", 0.9, 0.35))


PICTURES = {
    "normal": normal,
    "apretado": pressed,
    "no-mover": no_move,
    "recoger": pick_up,
    "atacar": attack,
    "atacar-asedio": siege,
    "apoyarse": lean,
    "sentarse": sit,
    "comandos": commands,
    "reparar": repair,
    "reparar-girado": blow,
    "reparar-derecho": raised,
} | {f"hablar{frame}": (lambda frame=frame: talk(frame)) for frame in range(6)}


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    side = CELL * SCALE
    sheet = Image.new("RGBA", (side * len(SHEET[0]), side * len(SHEET)), (0, 0, 0, 0))
    for row, names in enumerate(SHEET):
        for column, name in enumerate(names):
            picture = PICTURES[name]().picture()
            sheet.paste(picture, (column * side, row * side))
            if len(sys.argv) == 3:
                picture.save(Path(sys.argv[2]) / f"{name}.png")
    sheet.save(Path(sys.argv[1]) / "cursor.png", optimize=True)


if __name__ == "__main__":
    main()
