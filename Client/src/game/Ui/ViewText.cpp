#include "Ui/ViewText.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252BestFit.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Ui::ViewText
{
namespace
{
// 0x5f0cd6..0x5f0cef: the title box's width, 120 · W / 640 unsigned.
constexpr std::uint32_t TitleBoxDesignWidth = 120;
} // namespace

void Draw(Render::Frame::ITextDrawer& text, int x, int y, std::string_view utf8, Render::Text::FontKind font,
          const Render::Text::TextColors& colors)
{
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(utf8);
    if (bytes && !bytes->empty())
        text.Draw(x, y, *bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

void DrawCentered(Render::Frame::ITextDrawer& text, Core::PixelSize screen, int x, int y, std::string_view utf8,
                  Render::Text::FontKind font, const Render::Text::TextColors& colors)
{
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(utf8);
    if (!bytes)
        return;
    const Render::Text::TextExtent extent = text.Measure(font, *bytes);
    if (!bytes->empty())
        text.Draw(Render::Text::CenteredAt(x, extent, screen), y, *bytes,
                  Render::Text::TextStyle{.font = font, .colors = colors});
}

void DrawInTitleBox(Render::Frame::ITextDrawer& text, Core::PixelSize screen, int x, int y, std::string_view utf8,
                    Render::Text::FontKind font, const Render::Text::TextColors& colors)
{
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(utf8);
    if (!bytes)
        return;
    const int box = static_cast<int>(Render::PixelsFromReferenceX(TitleBoxDesignWidth, screen));
    if (bytes->empty() && box == 0)
        return;
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(text, font, *bytes, box);
    text.DrawColumns(x, y, *bytes, Render::Text::TextStyle{.font = font, .colors = colors}, -placed.textColumn,
                     placed.width);
}
} // namespace Client::Ui::ViewText
