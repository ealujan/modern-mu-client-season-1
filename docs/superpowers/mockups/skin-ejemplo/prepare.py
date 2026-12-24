"""Prepare the inputs of the example skin's mockups (not shipped): the game's skill atlases, a capture without the
season1 band, the count digit, cut from an existing capture. Usage: prepare.py OUT CAPTURE
DATA_INTERFACE LATO_DIR"""
import shutil
import sys
from pathlib import Path

from PIL import Image

out, capture, interface, lato = (Path(a) for a in sys.argv[1:5])
out.mkdir(parents=True, exist_ok=True)

for name in ("Skill", "skill2"):
    raw = (interface / f"{name}.OZJ").read_bytes()
    (out / f"{name}.jpg").write_bytes(raw[24:])  # OZJ is a JPEG behind a 24 byte header
for font in ("LatoLatin-Regular.ttf", "LatoLatin-Bold.ttf"):
    shutil.copy(lato / font, out / font)

world = Image.open(capture).convert("RGB")
world.save(out / "season1-captura.png")
# The band of the 1920 x 1080 capture lies on rows 984..1080; the mirror of the rows above takes its place, so the
# backdrop of the example keeps no piece of season1's bar at any size.
retouched = world.copy()
mirror = world.crop((0, 864, 1920, 984)).transpose(Image.FLIP_TOP_BOTTOM)
retouched.paste(mirror, (0, 984))
retouched.paste(mirror.crop((0, 0, 1920, 96)), (0, 984))
retouched.save(out / "mundo.png")


# The potions are drawn by the game over the slots; the mockup stands in with its own bottles (SVG, in bar.js).
digit = world.crop((765, 1017, 779, 1037)).convert("RGBA")
pixels = digit.load()
for y in range(digit.height):
    for x in range(digit.width):
        r, g, b, _ = pixels[x, y]
        pixels[x, y] = (r, g, b, int(255 * min(max((r + g + b) / 3 - 120, 0) / 60, 1.0)))
digit.save(out / "digito-3.png")
