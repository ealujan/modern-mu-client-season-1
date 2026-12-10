"""The identical interface spike's comparison (throwaway, never merged).

For each size it reads capture_identical.sh's four frames (ported-a, ported-b, rmlui-a, rmlui-b), leaves out the
pixels the world changed on its own (those that differ between a run's two frames) and the help banner's rows (Ui::SlideBanner
picks its message with rand() at a moment that depends on the frame count, so each run shows another one), and compares the ported bar with
the RmlUi one inside the bar's rectangle of the center canvas (reference rows 387 to 480). It prints the counts and
writes, per size, the three crops (ported, RmlUi, the difference times 8 with the left-out pixels in blue) and a 4x zoom
of the left end.

    python3 -I compare_identical.py <capture folder> <output folder> [--still]

With --still (captures made with STILL=1: the world black, no help banner) nothing is left out but what moved, which
should be nothing, and the third strip says only that black is equal.
"""

from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

BAR_TOP = 387
# The help banner's rows, in reference units (measured on the captures: its band and its letters).
BANNER_TOP = 413
BANNER_BOTTOM = 432
REFERENCE_WIDTH = 640
REFERENCE_HEIGHT = 480
DIFF_GAIN = 8
LABEL_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"


def center_canvas(width: int, height: int) -> tuple[int, int, float]:
    """Render::ScreenLayout's center canvas: its left, its top and its scale."""
    scale = min(width / REFERENCE_WIDTH, height / REFERENCE_HEIGHT)
    area_w = min(width, round(REFERENCE_WIDTH * scale))
    area_h = min(height, round(REFERENCE_HEIGHT * scale))
    return (width - area_w) // 2, (height - area_h) // 2, area_w / REFERENCE_WIDTH


def load(folder: Path, name: str) -> np.ndarray:
    return np.asarray(Image.open(folder / f"{name}.png").convert("RGB")).astype(np.int16)


def compare(folder: Path, out: Path, size: str, still: bool) -> None:
    ported_a, ported_b = load(folder, f"ported-{size}-a"), load(folder, f"ported-{size}-b")
    rmlui_a, rmlui_b = load(folder, f"rmlui-{size}-a"), load(folder, f"rmlui-{size}-b")
    height, width = ported_a.shape[:2]
    left, top, scale = center_canvas(width, height)
    y0 = top + int(BAR_TOP * scale)
    y1 = top + int(REFERENCE_HEIGHT * scale)
    x0, x1 = left, left + int(REFERENCE_WIDTH * scale)
    region = (slice(y0, y1), slice(x0, x1))
    moving = (np.abs(ported_a - ported_b).max(axis=2) > 0) | (np.abs(rmlui_a - rmlui_b).max(axis=2) > 0)
    moving = moving[region]
    banner = np.zeros_like(moving)
    if not still:
        banner[max(0, top + int(BANNER_TOP * scale) - y0) : top + int(np.ceil(BANNER_BOTTOM * scale)) - y0, :] = True
    moving = moving | banner
    delta = np.abs(ported_a - rmlui_a)[region].max(axis=2)
    kept = ~moving
    total = int(kept.sum())
    equal = int(((delta == 0) & kept).sum())
    close = int(((delta <= 2) & kept).sum())
    worst = int(delta[kept].max()) if total else 0
    big = int(((delta > 16) & kept).sum())
    print(
        f"{size}: bar {x1 - x0}x{y1 - y0} px, {int(moving.sum())} left out (moved by themselves{"" if still else ", the help banner"}), {total} compared: "
        f"{equal} equal ({100.0 * equal / max(total, 1):.2f} %), {close} within 2 levels "
        f"({100.0 * close / max(total, 1):.2f} %), {big} off by more than 16, the worst {worst}"
    )
    crop_ported = ported_a[region].astype(np.uint8)
    crop_rmlui = rmlui_a[region].astype(np.uint8)
    diff = np.clip(delta * DIFF_GAIN, 0, 255).astype(np.uint8)
    diff_rgb = np.stack([diff, diff, diff], axis=2)
    diff_rgb[moving & ~banner] = (40, 60, 140)
    diff_rgb[banner] = (90, 60, 20)
    gap = 28
    labels = (
        "Actual (main)",
        "RmlUi",
        "Diferencia x8: negro = igual" if still else "Diferencia x8 (azul: el mundo se movió; marrón: el cartel de ayuda)",
    )
    font = ImageFont.truetype(LABEL_FONT, 16) if Path(LABEL_FONT).exists() else ImageFont.load_default()
    sheet = Image.new("RGB", (x1 - x0, 3 * (y1 - y0) + 3 * gap), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    for index, part in enumerate((crop_ported, crop_rmlui, diff_rgb)):
        at = index * (y1 - y0 + gap)
        draw.text((6, at + 5), labels[index], fill=(230, 220, 190), font=font)
        sheet.paste(Image.fromarray(part), (0, at + gap))
    out.mkdir(parents=True, exist_ok=True)
    sheet.save(out / f"barra-{size}.png")
    # The left end, 4x, nearest: ported above, RmlUi below.
    zoom_w = int(170 * scale)
    pair = Image.new("RGB", (zoom_w * 4, 2 * (y1 - y0) * 4 + gap), (20, 20, 20))
    for index, part in enumerate((crop_ported, crop_rmlui)):
        piece = Image.fromarray(part[:, :zoom_w]).resize((zoom_w * 4, (y1 - y0) * 4), Image.NEAREST)
        pair.paste(piece, (0, index * ((y1 - y0) * 4 + gap)))
    ImageDraw.Draw(pair)
    pair.save(out / f"barra-{size}-izquierda-4x.png")


def main() -> None:
    folder, out = Path(sys.argv[1]), Path(sys.argv[2])
    still = "--still" in sys.argv[3:]
    sizes = sorted({p.name.split("-")[1] for p in folder.glob("ported-*-a.png")})
    for size in sizes:
        compare(folder, out, size, still)


if __name__ == "__main__":
    main()
