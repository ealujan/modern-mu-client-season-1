#include "Ui/HudText.h"

#include "Core/PixelSize.h"
#include "Kernel/HudState.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"

#include <string_view>

namespace Client::Ui
{
void NoteHudLine(const Render::Text::ITextMeasure& measure, Core::PixelSize screen, Kernel::HudState& hud,
                 std::string_view line)
{
    const Render::Text::TextExtent extent = measure.Measure(hud.dcFont, line);
    hud.arrowsTextWidth = Render::Text::DesignX(extent.width, screen);
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
}
} // namespace Client::Ui
