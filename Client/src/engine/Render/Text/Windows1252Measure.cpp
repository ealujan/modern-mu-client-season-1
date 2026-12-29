#include "Render/Text/Windows1252Measure.h"

#include "Core/Windows1252.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <algorithm>
#include <string_view>

namespace Client::Render::Text
{
namespace
{
constexpr unsigned char FirstNonAscii = 0x80;

bool IsAscii(std::string_view text)
{
    return std::ranges::all_of(text, [](char byte) { return static_cast<unsigned char>(byte) < FirstNonAscii; });
}
} // namespace

Windows1252Measure::Windows1252Measure(const ITextMeasure& measure) : m_measure(measure) {}

TextExtent Windows1252Measure::Measure(FontKind font, std::string_view text) const
{
    // The same bytes in both encodings, and nearly every text of a frame: no string is made for it.
    return m_measure.Measure(font, IsAscii(text) ? text : std::string_view(Core::DecodeWindows1252(text)));
}

float Windows1252Measure::LetterGrowth(FontKind font) const
{
    return m_measure.LetterGrowth(font);
}
} // namespace Client::Render::Text
