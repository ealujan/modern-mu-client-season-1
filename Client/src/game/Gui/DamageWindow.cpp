#include "Gui/DamageWindow.h"

#include "Combat/DamageView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiUnits.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"

#include <glm/ext/vector_int4.hpp>

#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Client::GameGui
{
FrontEndFields<Combat::DamageView>::Fields FrontEndFields<Combat::DamageView>::Of(const Combat::DamageView& view)
{
    Fields fields;
    fields.glyphs.reserve(view.glyphs.size());
    for (const Combat::DamageGlyphView& glyph : view.glyphs)
        fields.glyphs.push_back(
            {.left = glyph.left,
             .top = glyph.top,
             .width = glyph.width,
             .height = glyph.height,
             .digit = glyph.digit,
             .miss = glyph.digit == Combat::MissGlyph,
             // The shortest text that reads back as the same floats.
             .tint = std::format("{} {} {} {}", glyph.tint.red, glyph.tint.green, glyph.tint.blue, glyph.tint.alpha)});
    return fields;
}

std::span<const std::string_view> FrontEndFields<Combat::DamageView>::Zones()
{
    return {};
}

Core::Expected<std::unique_ptr<DamageWindow>, std::string> OpenTheDamageWindow(Gui::GuiHost& host)
{
    return DamageWindow::Open(host, "danio", "damage", Gui::GuiUnits::AreaPixels);
}

void DrawTheDamageWindow(DamageWindow& window, const Combat::DamageView& view, const glm::ivec4& viewport,
                         Core::PixelSize screen, Render::GuiDrawList& list)
{
    const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Stretch);
    window.Show(view, on);
    const std::size_t first = list.Commands().size();
    window.Draw(on, list);
    list.ClipFrom(
        first,
        {.x = viewport.x, .y = screen.height - (viewport.y + viewport.w), .width = viewport.z, .height = viewport.w});
}
} // namespace Client::GameGui
