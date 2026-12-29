#include "Render/Text/FreeTypeRasterizer.h"

#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Core/Utf8.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FallbackFaces.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"

// Defines the FT_*_H macros below: include-cleaner does not see that use.
#include <ft2build.h> // IWYU pragma: keep

#include FT_FREETYPE_H
#include FT_DRIVER_H
#include FT_IMAGE_H
#include FT_MODULE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TYPES_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Client::Render::Text
{
namespace
{
using Core::Unexpected;

// The largest font file read. Not from the original: a Latin-1 TTF weighs hundreds of KiB and a CJK collection a few
// tens of MiB; the cap keeps a device from being read whole.
constexpr std::uintmax_t MaxFontFileBytes = 64 * 1024 * 1024;

// One-bit hinting, without the font's bitmaps (FreeTypeRasterizer.h).
constexpr FT_Int32 LoadFlags = static_cast<FT_Int32>(FT_LOAD_TARGET_MONO | FT_LOAD_NO_BITMAP);

// One pixel in 26.6, the synthetic bold's widening.
constexpr FT_Pos OnePixel = 64;

struct LibraryDeleter
{
    void operator()(FT_Library library) const
    {
        FT_Done_FreeType(library);
    }
};

struct FaceDeleter
{
    void operator()(FT_Face face) const
    {
        FT_Done_Face(face);
    }
};

using LibraryHandle = std::unique_ptr<FT_LibraryRec_, LibraryDeleter>;
using FaceHandle = std::unique_ptr<FT_FaceRec_, FaceDeleter>;

std::string FreeTypeError(FT_Error error)
{
    // vcpkg's port lacks the error texts (the error-strings feature): the number.
    return std::format("error {:#04x} de FreeType", static_cast<unsigned>(error));
}

// The file's bytes, which FreeType reads from memory: so a path with non-ASCII letters opens on Windows too, where
// FT_New_Face wants the path in the ANSI code page.
Core::Expected<std::vector<FT_Byte>, std::string> ReadFontFile(const std::filesystem::path& path)
{
    const std::string name = Core::PathText(path);
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::status(path, error);
    if (status.type() == std::filesystem::file_type::not_found)
    {
        return Unexpected(std::format("no existe la fuente {}", name));
    }
    if (error)
    {
        return Unexpected(std::format("no se pudo leer la fuente {}: {}", name, Core::ErrorText(error)));
    }
    if (!std::filesystem::is_regular_file(status))
    {
        return Unexpected(std::format("la fuente {} no es un archivo", name));
    }
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error)
    {
        return Unexpected(std::format("no se pudo leer la fuente {}: {}", name, Core::ErrorText(error)));
    }
    if (size > MaxFontFileBytes)
    {
        return Unexpected(std::format("la fuente {} pasa de {} bytes", name, MaxFontFileBytes));
    }
    std::vector<FT_Byte> bytes(static_cast<std::size_t>(size));
    std::ifstream file(path, std::ios::binary);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file.is_open() || file.bad() || static_cast<std::uintmax_t>(file.gcount()) != size)
    {
        return Unexpected(std::format("no se pudo leer la fuente {}", name));
    }
    return bytes;
}

// The GDI cell with a positive height: the Windows ascent and descent of the OS/2 table (usWinAscent and
// usWinDescent), which in the runners' fonts match the hhea ones (*inferred*: from the LOGFONT and OS/2 docs). Without
// OS/2, the hhea ones.
struct CellMetrics
{
    FT_Long ascent = 0;
    FT_Long descent = 0;
};

CellMetrics CellOf(FT_Face face)
{
    const auto* os2 = static_cast<const TT_OS2*>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
    if (os2 != nullptr && os2->usWinAscent + os2->usWinDescent > 0)
    {
        return {static_cast<FT_Long>(os2->usWinAscent), static_cast<FT_Long>(os2->usWinDescent)};
    }
    return {static_cast<FT_Long>(face->ascender), -static_cast<FT_Long>(face->descender)};
}

// How a font's size is asked: its cell, CreateFontA's positive height, or its em, as a skin asks for its letters.
struct FontSize
{
    int pixels = 0;
    bool ofTheEm = false;
};

constexpr std::array AllFonts = {FontKind::Normal, FontKind::Bold, FontKind::BigBold, FontKind::OtherFace12,
                                 FontKind::Credits};

// A face at a font's size.
struct SizedFace
{
    FaceHandle face;
    // Widened one pixel, for a bold font whose face is not one.
    bool syntheticBold = false;
};

struct Glyph
{
    // None until the letter is asked for.
    const SizedFace* face = nullptr;
    FT_UInt index = 0;
    // Hinted, in pixels: what GetTextExtentPointA adds up.
    int advance = 0;
};

// The first code points, which nearly every text is made of, are found without a hash: the ones of Latin-1.
constexpr std::size_t DirectGlyphs = 256;

struct Font
{
    SizedFace main;
    // In pixels; the baseline is measured from the top.
    int height = 0;
    int baseline = 0;
    bool bold = false;
    // Opened when `main` first lacks a letter, which in most games is never.
    std::optional<std::vector<SizedFace>> fallbacks;
    std::array<Glyph, DirectGlyphs> direct{};
    std::unordered_map<char32_t, Glyph> others;
};
} // namespace

struct FreeTypeRasterizer::FontSizes
{
    // By FontKind.
    std::array<FontSize, AllFonts.size()> sizes{};
};

struct FreeTypeRasterizer::State
{
    // In this order: the bytes outlive the faces, and the faces close before the library (members are destroyed in
    // reverse).
    std::vector<FT_Byte> regularBytes;
    std::vector<FT_Byte> boldBytes;
    std::shared_ptr<const FallbackFaces> fallbacks;
    LibraryHandle library;
    std::array<Font, AllFonts.size()> fonts;

    // The letter's glyph in the font, found the first time it is asked for.
    [[nodiscard]] const Glyph& GlyphOf(Font& font, char32_t codePoint) const
    {
        Glyph& glyph = codePoint < DirectGlyphs ? font.direct[codePoint] : font.others[codePoint];
        if (glyph.face == nullptr)
        {
            glyph = Find(font, codePoint);
        }
        return glyph;
    }

    [[nodiscard]] Glyph Find(Font& font, char32_t codePoint) const;
};

namespace
{
// The glyph in its face's slot, with the synthetic bold if needed. Returns FreeType's error, or 0.
FT_Error LoadGlyph(const SizedFace& sized, FT_UInt index)
{
    const FT_Error error = FT_Load_Glyph(sized.face.get(), index, LoadFlags);
    if (error != 0)
    {
        return error;
    }
    FT_GlyphSlot slot = sized.face->glyph;
    if (sized.syntheticBold && slot->format == FT_GLYPH_FORMAT_OUTLINE)
    {
        // Widens the outline one pixel to the right (the left edge stays). An outline without area (some fonts'
        // underscore, which hinting flattens to a line) has no orientation and FT_Outline_EmboldenXY rejects it: the
        // letter stays as is, with its advance pixel.
        if (FT_Outline_Get_Orientation(&slot->outline) != FT_ORIENTATION_NONE)
        {
            const FT_Error embolden = FT_Outline_EmboldenXY(&slot->outline, OnePixel, 0);
            if (embolden != 0)
            {
                return embolden;
            }
        }
        slot->advance.x += OnePixel;
    }
    return 0;
}

int AdvanceInPixels(FT_GlyphSlot slot)
{
    return static_cast<int>((slot->advance.x + OnePixel / 2) / OnePixel);
}

// `scale` brings font units to 26.6 pixels, in 16.16.
FT_Error RequestScale(FT_Face face, FT_Fixed scale)
{
    FT_Size_RequestRec request{};
    request.type = FT_SIZE_REQUEST_TYPE_SCALES;
    request.width = scale;
    request.height = scale;
    return FT_Request_Size(face, &request);
}

// The face scaled so that `size.pixels` is its cell (ascent plus descent), as CreateFontA with a positive height, or
// its em; and the cell's height and baseline in pixels.
Core::Expected<void, std::string> Scale(Font& font, FontSize size, const std::string& name)
{
    const FT_Face face = font.main.face.get();
    const CellMetrics cell = CellOf(face);
    const FT_Long cellUnits = cell.ascent + cell.descent;
    if (cellUnits <= 0)
    {
        return Unexpected(std::format("la fuente {} no dice el alto de su celda", name));
    }
    const auto emUnits = static_cast<FT_Long>(face->units_per_EM);
    if (size.ofTheEm && emUnits <= 0)
    {
        return Unexpected(std::format("the font {} does not say its em", name));
    }
    const FT_Fixed scale = FT_DivFix(static_cast<FT_Long>(size.pixels) * OnePixel, size.ofTheEm ? emUnits : cellUnits);
    if (const FT_Error error = RequestScale(face, scale); error != 0)
    {
        return Unexpected(std::format("la fuente {} no toma el alto {}: {}", name, size.pixels, FreeTypeError(error)));
    }
    font.height = size.ofTheEm
                      ? static_cast<int>(std::lround(static_cast<double>(size.pixels) * static_cast<double>(cellUnits) /
                                                     static_cast<double>(emUnits)))
                      : size.pixels;
    font.baseline = static_cast<int>(std::lround(static_cast<double>(font.height) * static_cast<double>(cell.ascent) /
                                                 static_cast<double>(cellUnits)));
    return {};
}

// The font's face at its size. Error if the font gives no one-bit letters.
Core::Expected<void, std::string> SetUp(Font& font, FontSize size, const std::string& name)
{
    const FT_Face face = font.main.face.get();
    FT_Error error = FT_Select_Charmap(face, FT_ENCODING_UNICODE);
    if (error != 0)
    {
        return Unexpected(std::format("la fuente {} no tiene un mapa Unicode: {}", name, FreeTypeError(error)));
    }
    if (const auto scaled = Scale(font, size, name); !scaled.HasValue())
    {
        return Unexpected(scaled.Error());
    }

    // A test glyph must come out in one bit.
    error = LoadGlyph(font.main, FT_Get_Char_Index(face, 'A'));
    if (error == 0)
    {
        error = FT_Render_Glyph(face->glyph, FT_RENDER_MODE_MONO);
    }
    if (error != 0)
    {
        return Unexpected(std::format("la fuente {} no dibuja: {}", name, FreeTypeError(error)));
    }
    if (face->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_MONO)
    {
        return Unexpected(std::format("la fuente {} no da letras de un bit", name));
    }
    return {};
}

// The file's first face (0, also in a TTC collection). The bytes must outlive it (FT_New_Memory_Face does not copy
// them).
Core::Expected<FaceHandle, std::string> OpenFace(FT_Library library, std::span<const FT_Byte> bytes,
                                                 const std::string& name)
{
    FT_Face face = nullptr;
    const FT_Error error = FT_New_Memory_Face(library, bytes.data(), static_cast<FT_Long>(bytes.size()), 0, &face);
    if (error != 0)
    {
        return Unexpected(std::format("FreeType no abre la fuente {}: {}", name, FreeTypeError(error)));
    }
    return FaceHandle(face);
}

// The fallback at the font's pixels per em, so that its letters are as big as the ones beside them; no face if FreeType
// does not take it.
SizedFace OpenFallback(FT_Library library, const Font& font, const FallbackFace& fallback)
{
    const std::span bytes(reinterpret_cast<const FT_Byte*>(fallback.file.data()), fallback.file.size());
    auto opened = OpenFace(library, bytes, {});
    if (!opened.HasValue())
    {
        return {};
    }
    SizedFace sized{.face = std::move(opened).Value(), .syntheticBold = font.bold && !fallback.bold};
    const FT_Face main = font.main.face.get();
    const FT_Face face = sized.face.get();
    if (face->units_per_EM == 0 || FT_Select_Charmap(face, FT_ENCODING_UNICODE) != 0 ||
        RequestScale(face, FT_MulDiv(main->size->metrics.y_scale, main->units_per_EM, face->units_per_EM)) != 0)
    {
        return {};
    }
    return sized;
}

// The faces the font looks for a letter in after its own: a bold font's are the bold ones and then the others.
std::vector<SizedFace> OpenFallbacks(FT_Library library, const Font& font, const FallbackFaces& fallbacks)
{
    std::vector<SizedFace> faces;
    for (const bool bold : {true, false})
    {
        for (const FallbackFace& fallback : fallbacks)
        {
            if (fallback.bold != bold || (bold && !font.bold))
            {
                continue;
            }
            if (SizedFace face = OpenFallback(library, font, fallback); face.face != nullptr)
            {
                faces.push_back(std::move(face));
            }
        }
    }
    return faces;
}

// FreeType with the v35 interpreter (FreeTypeRasterizer.h), which is set before the faces open.
Core::Expected<LibraryHandle, std::string> OpenLibrary()
{
    FT_Library opened = nullptr;
    FT_Error error = FT_Init_FreeType(&opened);
    if (error != 0)
    {
        return Unexpected(std::format("FreeType no arranca: {}", FreeTypeError(error)));
    }
    LibraryHandle library(opened);
    FT_UInt interpreter = TT_INTERPRETER_VERSION_35;
    error = FT_Property_Set(opened, "truetype", "interpreter-version", &interpreter);
    if (error != 0)
    {
        return Unexpected(std::format("FreeType no tiene el intérprete v35: {}", FreeTypeError(error)));
    }
    return library;
}

// Bitmap rows top to bottom: with a negative pitch, buffer is the bottom row (ftimage.h) and adding pitch still goes
// down a row.
const unsigned char* TopRow(const FT_Bitmap& bitmap)
{
    if (bitmap.pitch >= 0 || bitmap.rows == 0)
    {
        return bitmap.buffer;
    }
    return bitmap.buffer + static_cast<std::ptrdiff_t>(bitmap.rows - 1) * -static_cast<std::ptrdiff_t>(bitmap.pitch);
}

// Copies a one-bit glyph to the ink with its corner at (left, top); what falls outside is lost, like TextOutA at the
// DIB's edge.
void CopyGlyph(const FT_Bitmap& bitmap, int left, int top, InkMask ink)
{
    const auto inkRows = static_cast<int>(ink.size() / TextBoxWidth);
    const unsigned char* row = TopRow(bitmap);
    for (unsigned int y = 0; y < bitmap.rows; ++y, row += bitmap.pitch)
    {
        const int inkRow = top + static_cast<int>(y);
        if (inkRow < 0 || inkRow >= inkRows)
        {
            continue;
        }
        for (unsigned int x = 0; x < bitmap.width; ++x)
        {
            const int inkColumn = left + static_cast<int>(x);
            if (inkColumn < 0 || inkColumn >= TextBoxWidth)
            {
                continue;
            }
            // FT_PIXEL_MODE_MONO: one bit per pixel, the leftmost in the high bit.
            const bool set = (row[x / 8] & (0x80u >> (x % 8))) != 0;
            if (set)
            {
                ink[static_cast<std::size_t>(inkRow * TextBoxWidth + inkColumn)] = 0xff;
            }
        }
    }
}
} // namespace

Glyph FreeTypeRasterizer::State::Find(Font& font, char32_t codePoint) const
{
    Glyph glyph{.face = &font.main, .index = FT_Get_Char_Index(font.main.face.get(), codePoint)};
    if (glyph.index == 0 && fallbacks != nullptr)
    {
        if (!font.fallbacks.has_value())
        {
            font.fallbacks = OpenFallbacks(library.get(), font, *fallbacks);
        }
        for (const SizedFace& face : *font.fallbacks)
        {
            if (const FT_UInt index = FT_Get_Char_Index(face.face.get(), codePoint); index != 0)
            {
                glyph = {.face = &face, .index = index};
                break;
            }
        }
    }
    // One that does not load is nothing, neither drawn nor measured.
    if (LoadGlyph(*glyph.face, glyph.index) == 0)
    {
        glyph.advance = AdvanceInPixels(glyph.face->face->glyph);
    }
    return glyph;
}

FreeTypeRasterizer::FreeTypeRasterizer(std::unique_ptr<State> state) : m_state(std::move(state)) {}

FreeTypeRasterizer::~FreeTypeRasterizer() = default;

Core::Expected<std::unique_ptr<FreeTypeRasterizer>, std::string>
FreeTypeRasterizer::Open(const std::filesystem::path& regular, const std::optional<std::filesystem::path>& bold,
                         const ScreenLayout& layout, std::shared_ptr<const FallbackFaces> fallbacks)
{
    FontSizes sizes;
    for (const FontKind kind : AllFonts)
    {
        sizes.sizes[static_cast<std::size_t>(kind)] = FontSize{.pixels = FontHeightFor(kind, layout)};
    }
    return OpenSized(regular, bold, sizes, std::move(fallbacks));
}

Core::Expected<std::unique_ptr<FreeTypeRasterizer>, std::string>
FreeTypeRasterizer::OpenAtEm(const std::filesystem::path& regular, const std::optional<std::filesystem::path>& bold,
                             int pixelsPerEm, std::shared_ptr<const FallbackFaces> fallbacks)
{
    FontSizes sizes;
    sizes.sizes.fill(FontSize{.pixels = pixelsPerEm, .ofTheEm = true});
    return OpenSized(regular, bold, sizes, std::move(fallbacks));
}

Core::Expected<std::unique_ptr<FreeTypeRasterizer>, std::string>
FreeTypeRasterizer::OpenSized(const std::filesystem::path& regular, const std::optional<std::filesystem::path>& bold,
                              const FontSizes& sizes, std::shared_ptr<const FallbackFaces> fallbacks)
{
    auto state = std::make_unique<State>();
    state->fallbacks = std::move(fallbacks);
    const std::string regularName = Core::PathText(regular);
    const std::string boldName = bold ? Core::PathText(*bold) : regularName;

    auto regularBytes = ReadFontFile(regular);
    if (!regularBytes.HasValue())
    {
        return Unexpected(regularBytes.Error());
    }
    state->regularBytes = std::move(regularBytes).Value();
    if (bold)
    {
        auto boldBytes = ReadFontFile(*bold);
        if (!boldBytes.HasValue())
        {
            return Unexpected(boldBytes.Error());
        }
        state->boldBytes = std::move(boldBytes).Value();
    }
    auto library = OpenLibrary();
    if (!library.HasValue())
    {
        return Unexpected(library.Error());
    }
    state->library = std::move(library).Value();

    for (const FontKind kind : AllFonts)
    {
        const bool fromBoldFile = bold.has_value() && IsBold(kind);
        const std::string& name = fromBoldFile ? boldName : regularName;
        auto face = OpenFace(state->library.get(), fromBoldFile ? state->boldBytes : state->regularBytes, name);
        if (!face.HasValue())
        {
            return Unexpected(face.Error());
        }
        Font& font = state->fonts[static_cast<std::size_t>(kind)];
        font.bold = IsBold(kind);
        font.main = SizedFace{.face = std::move(face).Value(), .syntheticBold = font.bold && !fromBoldFile};
        if (const auto ready = SetUp(font, sizes.sizes[static_cast<std::size_t>(kind)], name); !ready.HasValue())
        {
            return Unexpected(ready.Error());
        }
    }
    return std::unique_ptr<FreeTypeRasterizer>(new FreeTypeRasterizer(std::move(state)));
}

TextExtent FreeTypeRasterizer::Measure(FontKind font, std::string_view text) const
{
    Font& measured = m_state->fonts[static_cast<std::size_t>(font)];
    int width = 0;
    for (std::size_t offset = 0; offset < text.size();)
    {
        width += m_state->GlyphOf(measured, Core::NextUtf8CodePoint(text, offset)).advance;
    }
    return {width, measured.height};
}

void FreeTypeRasterizer::DrawInk(FontKind font, std::string_view text, int firstColumn, InkMask ink) const
{
    Font& drawn = m_state->fonts[static_cast<std::size_t>(font)];
    int pen = -firstColumn;
    for (std::size_t offset = 0; offset < text.size();)
    {
        const Glyph& glyph = m_state->GlyphOf(drawn, Core::NextUtf8CodePoint(text, offset));
        // A glyph that does not load or render gets no ink, and the text goes on with its advance, as Measure measures
        // it.
        const FT_GlyphSlot slot = glyph.face->face->glyph;
        if (LoadGlyph(*glyph.face, glyph.index) == 0 && FT_Render_Glyph(slot, FT_RENDER_MODE_MONO) == 0 &&
            slot->bitmap.pixel_mode == FT_PIXEL_MODE_MONO)
        {
            CopyGlyph(slot->bitmap, pen + slot->bitmap_left, drawn.baseline - slot->bitmap_top, ink);
        }
        pen += glyph.advance;
    }
}

int FreeTypeRasterizer::PixelsPerEm(FontKind font) const
{
    return static_cast<int>(m_state->fonts[static_cast<std::size_t>(font)].main.face->size->metrics.y_ppem);
}

unsigned FreeTypeRasterizer::InterpreterVersion() const
{
    FT_UInt version = 0;
    if (FT_Property_Get(m_state->library.get(), "truetype", "interpreter-version", &version) != 0)
    {
        return 0;
    }
    return version;
}
} // namespace Client::Render::Text
