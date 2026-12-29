"""The example skin's loading ground: carga-fondo.png, a warm light in the middle of the dark, which the two loading
screens stretch over the whole window.

    python carga.py <skin folder>    (Pillow and numpy)

It is 640 x 360 and opaque. So few levels between the light and the edges would show their steps on a big screen, so
each pixel is rounded up or down at random, the three channels together. The same input gives the same bytes.
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image

SIZE = (640, 360)
LIGHT, DARK = (33, 31, 31), (5, 5, 7)
# The light's middle and how far it reaches, in shares of the picture: wider than high, as the screen is.
MIDDLE, REACH = (0.5, 0.42), (0.62, 0.78)


def ground() -> Image.Image:
    width, height = SIZE
    across, down = np.meshgrid((np.arange(width) + 0.5) / width, (np.arange(height) + 0.5) / height)
    far = np.hypot((across - MIDDLE[0]) / REACH[0], (down - MIDDLE[1]) / REACH[1]).clip(0, 1)
    light = (np.cos(far * np.pi) + 1) / 2
    colors = np.asarray(DARK) + light[..., None] * (np.asarray(LIGHT) - np.asarray(DARK))
    rounding = np.random.default_rng(58).random((height, width, 1))
    return Image.fromarray(np.floor(colors + rounding).astype(np.uint8), "RGB")


if __name__ == "__main__":
    ground().save(Path(sys.argv[1]) / "carga-fondo.png", optimize=True)
