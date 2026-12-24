#include "Ui/DialogRows.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Kernel/HudState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/DialogView.h"
#include "Ui/GameHudContext.h"

#include <string>
#include <string_view>
#include <vector>

namespace Client::Ui
{
std::string_view FontNameOf(Render::Text::FontKind font)
{
    if (font == Render::Text::FontKind::Bold)
        return "bold";
    return font == Render::Text::FontKind::BigBold ? "bigbold" : "normal";
}

Render::Text::FontKind FontKindOf(std::string_view name)
{
    if (name == "bold")
        return Render::Text::FontKind::Bold;
    return name == "bigbold" ? Render::Text::FontKind::BigBold : Render::Text::FontKind::Normal;
}

void AddDialogRow(GameHudContext& context, std::vector<DialogRowView>& rows, const DialogRowPlace& place,
                  std::string_view bytes)
{
    Kernel::HudState& hud = context.hud;
    const Render::Text::TextExtent extent = context.text.Measure(hud.dcFont, bytes);
    const Core::PixelSize screen = context.sprites.Screen();
    hud.arrowsTextWidth = Render::Text::DesignX(extent.width, screen);
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
    rows.push_back({.text = Core::DecodeWindows1252(bytes),
                    .x = place.x,
                    .y = place.y,
                    .centered = place.centered,
                    .font = std::string(FontNameOf(hud.dcFont)),
                    .kind = std::string(place.kind),
                    .color = hud.textColors.text,
                    .background = hud.textColors.background});
}
} // namespace Client::Ui
