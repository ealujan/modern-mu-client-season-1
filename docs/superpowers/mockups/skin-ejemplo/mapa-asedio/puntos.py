"""puntos.py: draws who is on the example skin's siege map, 4 pixels a dp.

    asedio-punto.png        an actor: a bead, white for mu-dots to tint with its kind's colour
    asedio-punto-clan.png   one of the guild: the same bead inside a ring
    asedio-heroe.png        the hero's gold medallion
    asedio-heroe-rumbo.png  what turns with the hero, looking up: the arrow and the light in front
    asedio-heroe-onda.png   the ring that opens around the hero

It needs numpy and Pillow.
"""

from pathlib import Path

import numpy as np
from PIL import Image

SKIN = Path(__file__).resolve().parents[5] / "Client/assets/Interface/skins/ejemplo"
SCALE = 4
FINER = 8
INK = (0.03, 0.03, 0.045)
GOLD_LIGHT, GOLD, GOLD_DARK = (1.0, 0.93, 0.70), (0.93, 0.72, 0.36), (0.50, 0.34, 0.12)


class Picture:
    """A square of `size` dp with its centre at (0, 0), y down, drawn at FINER times its pixels."""

    def __init__(self, size: float) -> None:
        self.side = round(size * SCALE)
        steps = (np.arange(self.side * FINER) + 0.5) / (SCALE * FINER) - size / 2
        self.x, self.y = np.meshgrid(steps, steps)
        self.radius = np.hypot(self.x, self.y)
        # Premultiplied while it is drawn.
        self.pixels = np.zeros((*self.x.shape, 4))

    def put(self, colour, alpha) -> None:
        alpha = np.broadcast_to(np.asarray(alpha, dtype=float), self.x.shape)[..., None]
        colour = np.broadcast_to(np.asarray(colour, dtype=float), (*self.x.shape, 3))
        self.pixels = np.concatenate([colour * alpha, alpha], axis=-1) + self.pixels * (1 - alpha)

    def disc(self, colour, radius: float, alpha: float = 1) -> None:
        self.put(colour, (self.radius <= radius) * alpha)

    def ring(self, colour, inner: float, outer: float, alpha: float = 1) -> None:
        self.put(colour, ((self.radius > inner) & (self.radius <= outer)) * alpha)

    def shadow(self, radius: float, reach: float, alpha: float) -> None:
        self.put(INK, np.clip(1 - (self.radius - radius) / reach, 0, 1) ** 2 * alpha)

    def lit(self, light, middle, dark, radius: float):
        """The three tones of a ball or a rim of that radius, lit from above and the left."""
        side = np.clip((self.x * 0.45 + self.y * 0.9) / radius, -1, 1)[..., None]
        light, middle, dark = (np.asarray(tone) for tone in (light, middle, dark))
        return np.where(side < 0, middle + (light - middle) * -side, middle + (dark - middle) * side)

    def save(self, name: str) -> None:
        small = self.pixels.reshape(self.side, FINER, self.side, FINER, 4).mean(axis=(1, 3))
        alpha = small[..., 3:]
        colour = np.divide(small[..., :3], alpha, out=np.zeros_like(small[..., :3]), where=alpha > 0)
        data = np.round(np.clip(np.concatenate([colour, alpha], axis=-1), 0, 1) * 255).astype(np.uint8)
        Image.fromarray(data, "RGBA").save(SKIN / name, optimize=True)


def bead(picture: Picture, radius: float) -> None:
    picture.shadow(radius, 0.8, 0.75)
    picture.disc(INK, radius)
    core = radius - 0.45
    picture.disc(picture.lit((1, 1, 1), (0.86,) * 3, (0.52,) * 3, core), core)


def draw_the_actors() -> None:
    actor = Picture(5)
    bead(actor, 1.75)
    actor.save("asedio-punto.png")
    guild = Picture(7)
    guild.shadow(2.8, 0.7, 0.6)
    guild.ring(INK, 1.6, 2.95)
    guild.ring((1, 1, 1), 2.2, 2.7)
    bead(guild, 1.8)
    guild.save("asedio-punto-clan.png")


def draw_the_hero() -> None:
    medal = Picture(12)
    medal.shadow(4.4, 1.5, 0.7)
    medal.disc(INK, 4.6)
    medal.disc(medal.lit(GOLD_LIGHT, GOLD, GOLD_DARK, 4.3), 4.3)
    medal.disc(INK, 3.45)
    medal.disc(medal.lit((0.17, 0.15, 0.13), (0.10, 0.095, 0.10), (0.05, 0.05, 0.06), 3.2), 3.2)
    medal.save("asedio-heroe.png")

    ahead = Picture(32)
    away = np.degrees(np.arctan2(np.abs(ahead.x), -ahead.y))
    beam = np.clip((34 - away) / 14, 0, 1) * np.clip(1 - (ahead.radius - 4.4) / 11, 0, 1) ** 1.6
    ahead.put((1.0, 0.86, 0.52), beam * (ahead.radius > 4.4) * 0.85)
    # The arrow, with its notch behind: each half in its own tone, as a cut stone.
    tip, wing, foot, notch = -2.65, 1.95, 1.95, 0.85
    along = (ahead.y - tip) / (foot - tip)
    inside = (along >= 0) & (np.abs(ahead.x) <= wing * along)
    inside &= ahead.y <= notch + (foot - notch) * np.abs(ahead.x) / wing
    ahead.put(np.where(ahead.x[..., None] < 0, GOLD_LIGHT, GOLD), inside)
    ahead.save("asedio-heroe-rumbo.png")

    wave = Picture(20)
    wave.put(INK, np.exp(-(((wave.radius - 8.6) / 0.95) ** 2)) * 0.5)
    wave.put((1.0, 0.88, 0.56), np.exp(-(((wave.radius - 8.6) / 0.5) ** 2)))
    wave.put((1.0, 0.84, 0.48), np.clip((wave.radius - 5) / 3.6, 0, 1) ** 2 * (wave.radius < 8.6) * 0.28)
    wave.save("asedio-heroe-onda.png")


if __name__ == "__main__":
    draw_the_actors()
    draw_the_hero()
