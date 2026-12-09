#!/usr/bin/env python3
"""Spike: the art of the modern bar that upscale.py does not make.

- gem_red, gem_blue and their _empty twins: the orbs of menu_red/menu_blue (upscale.py's 4x PNGs) cut out of the bar's
  stone. The original's orb is a crop of the strip, so the claw that grips it and the dark stone around it come along;
  a mask of the gem's own hue (the red or the blue well above the other two channels, or a bright highlight of that hue),
  closed, with the holes filled and the outside flooded from the border, keeps the gem alone. The empty twin takes the
  full gem's mask. The claw's tip leaves a notch on the inner side, which the document covers with a gold prong.
- skill_lunge: Lunge's icon (skill 20, the 20th cell: column 3 of row 2) from Skill.OZJ, 20 x 28 at (102, 75), 4x.

Throwaway: run it from the repo root after upscale.py.

    python3 -I spike/tools/hud_art.py
"""
import io
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
ART = ROOT / "Client/assets/Spike/art"
SKILLS = ROOT / "Client/assets/Data/Interface/Skill.OZJ"
OZJ_PREFIX = 24


def gem_mask(path: Path, hue: str) -> Image.Image:
    pixels = np.asarray(Image.open(path).convert("RGB")).astype(int)
    red, green, blue = pixels[..., 0], pixels[..., 1], pixels[..., 2]
    if hue == "red":
        score, highlight = red - np.maximum(green, blue), red > green + 20
    else:
        score, highlight = blue - np.maximum(red, green), blue > red + 20
    bright = (pixels.sum(axis=2) > 450) & highlight
    mask = Image.fromarray((((score > 60) | bright) * 255).astype("uint8"))
    mask = mask.filter(ImageFilter.MaxFilter(5)).filter(ImageFilter.MinFilter(5))
    width, height = mask.size
    border = [(x, y) for x in range(width) for y in (0, height - 1)]
    border += [(x, y) for y in range(height) for x in (0, width - 1)]
    for seed in border:
        if mask.getpixel(seed) == 0:
            ImageDraw.floodfill(mask, seed, 128)
    gem = Image.fromarray(np.where(np.asarray(mask) == 128, 0, 255).astype("uint8"))
    gem = gem.filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5))
    return gem.filter(ImageFilter.GaussianBlur(1.0))


def main() -> int:
    for hue in ("red", "blue"):
        mask = gem_mask(ART / f"menu_{hue}.png", hue)
        for kind in ("", "_empty"):
            gem = Image.open(ART / f"menu_{hue}{kind}.png").convert("RGBA")
            gem.putalpha(mask)
            gem.save(ART / f"gem_{hue}{kind}.png", optimize=True)
    sheet = Image.open(io.BytesIO(SKILLS.read_bytes()[OZJ_PREFIX:])).convert("RGB")
    lunge = sheet.crop((102, 75, 122, 103)).resize((80, 112), Image.LANCZOS)
    lunge.save(ART / "skill_lunge.png", optimize=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
