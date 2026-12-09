#!/usr/bin/env python3
"""Spike: 4x HD versions of the original interface textures the RmlUi documents use.

.OZJ is a JPEG after a 24-byte header (OzjPrefixSize, Client/src/engine/Data/Textures/OzjTexture.h), .OZT a TGA after a
4-byte header (OztPrefixSize, OztTexture.h; the TGA's own 18-byte header follows, 32 bpp). Lanczos 4x, a mild unsharp
mask on the color (never on the alpha), PNG out. Throwaway: run it from the repo root.

    python3 -I spike/tools/upscale.py
"""
import io
import sys
from pathlib import Path

from PIL import Image, ImageEnhance, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Client/assets/Data/Interface"
TARGET = ROOT / "Client/assets/Spike/art"
SCALE = 4
OZJ_PREFIX = 24
OZT_PREFIX = 4

# Only what the documents draw (TextureSets.h: the slots 0xe6.. of the bar and 0x104.. of the inventory).
TEXTURES = [
    # The bar: left, middle and right strips, the orbs, the three buttons, the AG fill and the commands button.
    "Menu01_new", "Menu02", "Menu03_new", "Menu_Red", "Menu_Blue", "Menu_Party", "Menu_Character", "Menu_Inventory",
    "Menu03_new_AG", "menu01_new2",
    # The inventory window: the two halves of its back, the equipment backgrounds, the grid cell, the zen box, close.
    "Item_Back01", "Item_Back02", "Item_Cap", "Item_Upper", "Item_Lower", "Item_Weapon01", "Item_Weapon02",
    "Item_Gloves", "Item_Boots", "Item_NeckLace", "Item_Ring", "Item_Wing", "Item_Fairy", "Item_box", "Item_Money",
    "exit_01", "exit_02", "setitem",
    # The tooltip's frame.
    "Message_box",
    # The login: the window, the field, OK and cancel (0x641700), and the server list (group and server buttons, the
    # corner of server_deco_all).
    "login_back", "login_me", "message_ok_b_all", "loding_cancel_b_all", "cha_bt", "server_b2_all", "server_deco_all",
    # The login's footer (0x641000): the Credit button beside server_menu_b_all's Menu, around deco's ornament.
    "server_credit_b_all",
    # The selection bar: the ornament and the create, menu, connect and delete buttons (0x63e820).
    "deco", "b_create", "server_menu_b_all", "b_connect", "b_delete",
]


def find(name: str) -> Path:
    wanted = {name.lower() + ".ozj", name.lower() + ".ozt"}
    for path in SOURCE.iterdir():
        if path.name.lower() in wanted:
            return path
    raise FileNotFoundError(name)


def decode(path: Path) -> Image.Image:
    raw = path.read_bytes()
    if path.suffix.lower() == ".ozj":
        image = Image.open(io.BytesIO(raw[OZJ_PREFIX:]))
    else:
        image = Image.open(io.BytesIO(raw[OZT_PREFIX:]))
    return image.convert("RGBA")


def upscale(image: Image.Image) -> Image.Image:
    big = image.resize((image.width * SCALE, image.height * SCALE), Image.LANCZOS)
    red, green, blue, alpha = big.split()
    color = Image.merge("RGB", (red, green, blue)).filter(ImageFilter.UnsharpMask(radius=1.6, percent=55, threshold=2))
    red, green, blue = color.split()
    return Image.merge("RGBA", (red, green, blue, alpha))


def darkened(image: Image.Image) -> Image.Image:
    """The empty orb: the same gem, dim and cold, under the filled part."""
    red, green, blue, alpha = image.split()
    color = Image.merge("RGB", (red, green, blue))
    color = ImageEnhance.Color(color).enhance(0.45)
    color = ImageEnhance.Brightness(color).enhance(0.22)
    red, green, blue = color.split()
    return Image.merge("RGBA", (red, green, blue, alpha))


def main() -> int:
    TARGET.mkdir(parents=True, exist_ok=True)
    total = 0
    for name in TEXTURES:
        source = decode(find(name))
        big = upscale(source)
        out = TARGET / (name.lower() + ".png")
        big.save(out, optimize=True)
        total += out.stat().st_size
        if name in ("Menu_Red", "Menu_Blue"):
            empty = TARGET / (name.lower() + "_empty.png")
            darkened(big).save(empty, optimize=True)
            total += empty.stat().st_size
        print(f"{name}: {source.size} -> {big.size}")
    print(f"total {total / 1e6:.1f} MB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
