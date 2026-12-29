"""numeros.py: writes the example skin's numeros.png, the damage numbers' atlas (danio.rml).

Ten digits of 48 x 48, three pixels for each one of the game's FontTest.tga, and under them the word of a miss, of 96 x 45.
White with a dark edge: the game multiplies each by its colour, which leaves the edge dark. A digit is where the game's
is in its square, since the next one starts at half of it.
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SKIN = Path(__file__).resolve().parents[4] / "Client/assets/Interface/skins/ejemplo"
CELL = 48
CENTRE = (26, 25)
MISS = (0, 51, 96, 45)
EDGE = 3
DARK = (10, 9, 8)


def letter(size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(SKIN / "letra-negrita.ttf"), size)


def write(atlas: Image.Image, text: str, centre: tuple[float, float], font: ImageFont.FreeTypeFont) -> None:
    # Drawn four times larger and brought down, so that the thin curves keep their shape.
    draw = ImageDraw.Draw(atlas)
    left, top, right, bottom = font.getbbox(text)
    at = (centre[0] * 4 - (left + right) / 2, centre[1] * 4 - (top + bottom) / 2)
    draw.text(at, text, font=font, fill=(255, 255, 255, 255), stroke_width=EDGE * 4, stroke_fill=(*DARK, 255))


def main() -> None:
    size = (CELL * 10, MISS[1] + MISS[3])
    # The empty pixels are dark too: the card mixes them with the edge's.
    large = Image.new("RGBA", (size[0] * 4, size[1] * 4), (*DARK, 0))
    for digit in range(10):
        write(large, str(digit), (CELL * digit + CENTRE[0], CENTRE[1]), letter(54 * 4))
    write(large, "Miss", (MISS[0] + MISS[2] / 2 + 2, MISS[1] + MISS[3] / 2), letter(42 * 4))
    large.resize(size, Image.Resampling.BOX).save(SKIN / "numeros.png", optimize=True)


if __name__ == "__main__":
    main()
