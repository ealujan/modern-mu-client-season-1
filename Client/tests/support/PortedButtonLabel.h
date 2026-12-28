#pragma once

#include "Core/PixelSize.h"
#include "Render/ButtonQuads.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/Button.h"
#include "Ui/Widget.h"

#include <string_view>

namespace Client::Tests
{
// 0x63c710, a button's label as the ported drawing put it, which mu-button is tested against: the font
// DAT_05763560 in the state's color, centered in the button's width (0x467060's mode 2).
inline void DrawPortedButtonLabel(Render::Frame::ITextDrawer& text, Core::PixelSize screen, const Ui::Button& button,
                                  std::string_view label)
{
    const auto color = button.LabelColorLeft(screen);
    if (!color)
        return;
    constexpr Render::Text::FontKind Font = Render::Text::FontKind::OtherFace12;
    const Ui::Rect area = button.Area();
    const Render::Text::TextExtent extent = text.Measure(Font, label);
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(area.width, extent.width);
    const int y = Render::ButtonLabelTop(area.y, area.height, extent.height, button.Pressed(), screen);
    text.DrawColumns(Render::Text::DesignX(area.x, screen), y, label,
                     Render::Text::TextStyle{Font, Render::Text::TextColors{.text = *color}}, -placed.textColumn,
                     placed.width);
}
} // namespace Client::Tests
