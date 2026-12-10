"""The identical interface spike's whole-screen comparison (throwaway, never merged).

For each size it reads capture_identical.sh's frames (ported-<size>-a and rmlui-<size>-a, captured with STILL=1 so only
the interface can differ) and compares every pixel of the screen. It prints the counts and writes, per size:

- pantalla-<size>.png: the whole screen, actual and RmlUi side by side, and the difference times 8 below (black is
  equal); halved past 1280 wide, the difference by its maximum so no differing pixel is lost.
- <name>-<size>.png with --window: a window's rectangle at full size, actual, RmlUi and the difference side by side.

    python3 -I compare_screens.py <capture folder> <output folder> [--window name,canvas,x0,y0,x1,y1 ...]

A window is given in reference units of its canvas (left, center or right, Render::ScreenLayout).
"""

from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

REFERENCE_WIDTH = 640
REFERENCE_HEIGHT = 480
DIFF_GAIN = 8
LABEL_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
GAP = 30


def canvas_origin(width: int, height: int, canvas: str) -> tuple[int, int, float]:
    """Render::ScreenLayout's canvas: its left, its top and its scale."""
    scale = min(width / REFERENCE_WIDTH, height / REFERENCE_HEIGHT)
    area_w = min(width, round(REFERENCE_WIDTH * scale))
    area_h = min(height, round(REFERENCE_HEIGHT * scale))
    top = (height - area_h) // 2
    if canvas == "left":
        return 0, top, area_w / REFERENCE_WIDTH
    if canvas == "right":
        return width - area_w, top, area_w / REFERENCE_WIDTH
    return (width - area_w) // 2, top, area_w / REFERENCE_WIDTH


def load(folder: Path, name: str) -> np.ndarray:
    return np.asarray(Image.open(folder / f"{name}.png").convert("RGB")).astype(np.int16)


def font(size: int) -> ImageFont.ImageFont:
    return ImageFont.truetype(LABEL_FONT, size) if Path(LABEL_FONT).exists() else ImageFont.load_default()


def diff_picture(delta: np.ndarray) -> np.ndarray:
    diff = np.clip(delta * DIFF_GAIN, 0, 255).astype(np.uint8)
    picture = np.stack([diff, diff, diff], axis=2)
    # A differing pixel too faint to see after the gain is shown dark red.
    faint = (delta > 0) & (diff < 48)
    picture[faint] = (120, 0, 0)
    return picture


def halve(picture: np.ndarray, by_max: bool) -> np.ndarray:
    height, width = picture.shape[:2]
    cut = picture[: height // 2 * 2, : width // 2 * 2]
    blocks = cut.reshape(height // 2, 2, width // 2, 2, 3)
    if by_max:
        return blocks.max(axis=(1, 3)).astype(np.uint8)
    return blocks.mean(axis=(1, 3)).round().astype(np.uint8)


def stats(label: str, delta: np.ndarray) -> str:
    total = delta.size
    equal = int((delta == 0).sum())
    close = int((delta <= 2).sum())
    return (
        f"{label}: {total} px, {equal} equal ({100.0 * equal / total:.2f} %), {close} within 2 levels "
        f"({100.0 * close / total:.2f} %), the worst {int(delta.max())}"
    )


def screen_sheet(out: Path, size: str, ported: np.ndarray, rmlui: np.ndarray, delta: np.ndarray) -> None:
    width = ported.shape[1]
    parts = [ported.astype(np.uint8), rmlui.astype(np.uint8), diff_picture(delta)]
    if width > 1280:
        parts = [halve(parts[0], False), halve(parts[1], False), halve(parts[2], True)]
    h, w = parts[0].shape[:2]
    sheet = Image.new("RGB", (2 * w + 12, 2 * (h + GAP)), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    labels = ("Actual (main)", "RmlUi", "Diferencia x8: negro = igual")
    places = ((0, 0), (w + 12, 0), (0, h + GAP))
    for (x, y), label, part in zip(places, labels, parts):
        draw.text((x + 6, y + 6), label, fill=(230, 220, 190), font=font(18))
        sheet.paste(Image.fromarray(part), (x, y + GAP))
    equal = 100.0 * float((delta == 0).sum()) / delta.size
    draw.text(
        (w + 18, h + GAP + 6),
        f"{size}: {equal:.2f} % de los píxeles iguales, la peor diferencia {int(delta.max())} de 255",
        fill=(230, 220, 190),
        font=font(18),
    )
    sheet.save(out / f"pantalla-{size}.png")


def window_sheet(out: Path, size: str, spec: str, ported: np.ndarray, rmlui: np.ndarray, delta: np.ndarray) -> str:
    name, canvas, *box = spec.split(",")
    x0, y0, x1, y1 = (float(v) for v in box)
    height, width = ported.shape[:2]
    left, top, scale = canvas_origin(width, height, canvas)
    px0, py0 = left + int(x0 * scale), top + int(y0 * scale)
    px1, py1 = min(width, left + int(np.ceil(x1 * scale))), min(height, top + int(np.ceil(y1 * scale)))
    region = (slice(py0, py1), slice(px0, px1))
    parts = [ported[region].astype(np.uint8), rmlui[region].astype(np.uint8), diff_picture(delta[region])]
    h, w = parts[0].shape[:2]
    sheet = Image.new("RGB", (3 * w + 24, h + GAP), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    for index, (label, part) in enumerate(zip(("Actual", "RmlUi", "Diferencia x8"), parts)):
        draw.text((index * (w + 12) + 4, 6), label, fill=(230, 220, 190), font=font(16))
        sheet.paste(Image.fromarray(part), (index * (w + 12), GAP))
    sheet.save(out / f"{name}-{size}.png")
    return stats(f"{size} {name} ({w}x{h})", delta[region])


def main() -> None:
    folder, out = Path(sys.argv[1]), Path(sys.argv[2])
    windows = [arg for arg in sys.argv[3:] if not arg.startswith("--")]
    out.mkdir(parents=True, exist_ok=True)
    sizes = sorted({p.name.split("-")[1] for p in folder.glob("ported-*-a.png")})
    for size in sizes:
        ported, rmlui = load(folder, f"ported-{size}-a"), load(folder, f"rmlui-{size}-a")
        delta = np.abs(ported - rmlui).max(axis=2)
        print(stats(f"{size} screen", delta))
        screen_sheet(out, size, ported, rmlui, delta)
        for spec in windows:
            print(window_sheet(out, size, spec, ported, rmlui, delta))


if __name__ == "__main__":
    main()
