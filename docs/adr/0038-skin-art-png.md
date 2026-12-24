# 0038. A skin's art is PNG, through stb_image

**Status** · Accepted as step 5 of [the interface as data and skins](../superpowers/specs/2026-12-12-interface-data-and-skins-design.md)
(2026-12-14). It amends [ADR 0028](0028-shared-library-modules.md) as [ADR 0036](0036-rmlui.md) did: one more outside
library with one owner, `Engine`.

## Context

- **What a skin needs.** A new skin may bring its own art in its folder, and the spec says it draws with common
  elements: smooth images, boxes, transitions. The game's art is the original's OZJ and OZT, which `Data/Textures`
  reads as the original does: a power-of-2 buffer capped at 512, JPEG without alpha, TGA read by the original's reader.
  A picture drawn for a skin has no original to match and wants its own size, alpha and more than 512 pixels.
- **What a skin's artist has.** Any editor saves PNG, with alpha, in gray, palette, 16-bit or interlaced.
- **Constraints.** One owner per outside library (ADR 0028). The shipped build carries its skins inside the executable,
  so the art is read from the skin files (a folder or the executable's data) and decoded from memory.

## Decision

1. **PNG only, decoded by stb_image** (the `stb` vcpkg port, public domain or MIT, header only). `PngImage.cpp` in
   `engine/Data/Textures` is the only file that includes it, compiled static (`STB_IMAGE_STATIC`) with `STBI_ONLY_PNG`
   and `STBI_NO_STDIO`: no new binary, no symbol outside `libEngine`. `DecodePng` gives RGBA from the top row at the
   image's own size, refuses a side over 4096 from the header before allocating, and reports `stbi_failure_reason` for
   anything else.
2. **How the GUI draws it.** `GuiTextures::Load("skins/<skin>/<file>.png")` reads the file through the skin files,
   multiplies the colors by the alpha (RmlUi's convention) and samples Linear and Clamp, so a document scales it
   smoothly and `repeat` is not a tiling. Another extension under `skins/` is an error in the log. `GuiDevTools`
   reloads a saved PNG as it reloads `Data/` art, from the skin files' stamp.
3. **Letters travel the same way.** `@font-face { src: "letra.ttf" }` names a file of the skin's folder, as RmlUi's
   documentation says. RmlUi passes `src` to the file interface as written, so the file interface reads a path without
   a folder from the folder of the document being loaded or restyled.

## Rejected

- **libpng:** a second static zlib beside Crashpad's, and a library to link for the one format.
- **lodepng:** another port for the same job.
- **JPG and TGA only:** JPG has no alpha, and the TGA reader is the original's, capped at 512 with a power-of-2 buffer.

## Consequences

- **Gained:** a skin's artist saves PNG from any editor and the art is the size he drew.
- **Lost:** one more header in the build. The CL1 plans rejected stb_image for the original's formats, whose bytes it
  does not promise; that stays true, and this decoder never reads an OZJ or an OZT.
- **Limit:** a hostile PNG can force a large temporary allocation: stb_image's zlib buffer doubles as it inflates, and
  its last doubling lands between 2 and 4 GiB (it stops once the size passes UINT_MAX / 2, stb_image 2.28). The side
  limit (4096) is checked from the header before the pixels are allocated, but not what the compressed stream expands
  to, and the allocator is not changed. Skin files come from the developer's folder or the executable, which a player
  cannot supply, so the risk is accepted.
- **Fonts:** a document with `@font-face` reads its font file again on every load, but a font saved while playing is
  ignored until the next start: RmlUi 6.3 keys a face by family, style and weight (FontProvider.cpp:198,
  FontFamily.cpp:56), so the first file loaded under a key stays. Two skins that use the same family name share the
  first file loaded. The skins guide repeats this.
