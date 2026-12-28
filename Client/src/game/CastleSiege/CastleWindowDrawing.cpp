#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindows.h"
#include <vector>

#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowDrawing.h"
#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Math/Ftol.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Ui/BoxedText.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HelpView.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/Widget.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege
{
namespace CastleDraw
{
Ui::BoxedText Boxed(Ui::GameHudContext& context, std::string_view bytes, std::int32_t width)
{
    const auto box = Math::OriginalFtolLow(static_cast<double>(Render::RatioX(context.sprites.Screen())) *
                                           static_cast<double>(static_cast<float>(width)))
                         .value_or(0);
    return Ui::WindowDrawing::CenteredText(context, bytes, box);
}

std::string_view KindOfTheDc(const Ui::GameHudContext& context)
{
    constexpr Render::PackedColor Pink{0xff947bbbu};
    constexpr Render::PackedColor Black{0xff000000u};
    if (context.hud.textColors.text == Pink)
        return "rosa";
    if (context.hud.textColors.text == Black)
        return "negro";
    return context.hud.dcFont == Render::Text::FontKind::Bold ? "titulo" : "normal";
}

void AddLine(Ui::GameHudContext& context, std::vector<CastleTextView>& lines, std::string_view slot, LinePlace at,
             std::string_view bytes)
{
    lines.push_back({.text = Boxed(context, bytes, at.width),
                     .kind = std::string(KindOfTheDc(context)),
                     .slot = std::string(slot),
                     .left = at.left,
                     .top = at.top});
}

Core::Expected<void, std::string> AddText(Ui::GameHudContext& context, std::vector<CastleTextView>& lines,
                                          std::string_view slot, LinePlace at, std::uint32_t address)
{
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddLine(context, lines, slot, at, text.Value());
    return {};
}

Core::Expected<void, std::string> FillButton(Ui::GameHudContext& context, Ui::OldButton& button, CastleButtonId id,
                                             std::int32_t x, std::int32_t y, std::uint32_t label, std::int32_t state,
                                             CastleButtonView& view)
{
    if (label != 0)
    {
        auto text = CastleUi::Text(context.texts, label);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        button.label = std::move(text).Value();
    }
    button.base.x = x;
    button.base.y = y;
    button.base.state = state;
    view.id = id;
    view.font = context.hud.dcFont;
    view.look = Ui::FillTheButton(button,
                                  {.sprites = context.sprites,
                                   .measure = context.measure,
                                   .dcFont = context.hud.dcFont,
                                   .textColors = context.hud.textColors},
                                  {.mouseX = context.mouse.x, .mouseY = context.mouse.y});
    view.shown = view.look.shown;
    return {};
}

Core::Expected<void, std::string> FillBack(Ui::GameHudContext& context, std::uint32_t title, Ui::BoxedText& view)
{
    context.hud.textColors = {.text = Render::PackedColor{0xffffffffu}};
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    auto text = CastleUi::Text(context.texts, title);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    view = Boxed(context, text.Value());
    return {};
}

Ui::Rect Placed(const CastlePorts* ports, CastleLayer layer, const CastleViews& views, std::string_view zone, int index,
                Ui::Rect original)
{
    if (ports == nullptr || !ports->place || !ports->zone)
        return original;
    ports->place(layer, views);
    return ports->zone(layer, zone, index).value_or(original);
}

Ui::Point PlaceTheButton(const CastlePorts* ports, CastleLayer layer, const CastleViews& views, Ui::OldButton& button,
                         CastleButtonId id, const Ui::Rect& original)
{
    const Ui::Rect box = Placed(ports, layer, views, "boton", static_cast<int>(id), original);
    button.base.width = box.width;
    button.base.height = box.height;
    return {.x = box.x, .y = box.y};
}

Core::Expected<void, std::string> FillClose(Ui::GameHudContext& context, Ui::Rect button, Ui::HelpView& help)
{
    if (Ui::WindowDrawing::MouseInSquare(context, static_cast<float>(button.x), static_cast<float>(button.y),
                                         static_cast<float>(button.width)))
    {
        auto text = CastleUi::Text(context.texts, 0x7706814);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        help = {.shown = true, .text = Core::DecodeWindows1252(text.Value())};
        Ui::WindowDrawing::LeaveTheCloseHelp(context);
    }
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    return {};
}
} // namespace CastleDraw

namespace
{
// What the ported drawing of a window with `button` left in the batch, for what
// draws after it: white and textured; in the opaque blend after a shown button,
// in alpha after a disabled one, and without the alpha test without one. The
// close button's help gives the blend back, which in alpha brings the test with
// it.
void LeaveTheBatch(Render::SpriteBatch& sprites, const CastleButtonView& button, bool help)
{
    Ui::OldDraw::WhiteWithTexture(sprites);
    const bool disabled = button.look.kind == "deshabilitado";
    if (!button.shown)
        sprites.SetBlendWithoutAlphaTest();
    else
        sprites.SetBlend(disabled ? Render::BlendMode::Alpha : Render::BlendMode::Opaque);
    if (help && (!button.shown || disabled))
        sprites.SetBlend(Render::BlendMode::Alpha);
}

// The layer's document shows the view, and from then the steps read its zones.
bool ShownByADocument(CastleSiegeState& castle, CastleLayer layer, const CastleViews& views)
{
    if (castle.windowPorts == nullptr || !castle.windowPorts->show || !castle.windowPorts->show(layer, views))
        return false;
    castle.windowZones.at(static_cast<std::size_t>(layer)).Drawn();
    return true;
}

Core::Expected<void, std::string> DrawTheRegistrationWindow(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    CastleRegistrationView view;
    if (auto filled = CastleDraw::FillTheRegistration(context, castle.registration, view, castle.windowPorts);
        !filled.HasValue())
        return filled;
    if (ShownByADocument(castle, CastleLayer::Registration, {.registration = &view}))
        LeaveTheBatch(context.sprites, view.button, view.closeHelp.shown);
    return {};
}

// What Senior's window left in the batch: white and textured, in its close
// button's blend. The close help gives back alpha with its test.
void LeaveTheBatch(Render::SpriteBatch& sprites, const CastleSeniorView& view)
{
    Ui::OldDraw::WhiteWithTexture(sprites);
    if (view.closeMode == "alpha-notest" && !view.closeHelp.shown)
        sprites.SetBlendWithoutAlphaTest();
    else
        sprites.SetBlend(view.closeMode == "opaque" ? Render::BlendMode::Opaque : Render::BlendMode::Alpha);
}

// The craft's places as the page's document gives them: the window 3 units to
// the right of its art, and the grid 2 units above its cells. A box the
// document lacks stays the original's. The corner is written again only when
// the window moved since the last draw.
void TakeTheCraftsLayout(Ui::GameUiState& ui, const CastlePorts& ports)
{
    const std::optional<Ui::Rect> window = ports.zone(CastleLayer::Senior, "ventana", -1);
    const std::optional<Ui::Rect> grid = ports.zone(CastleLayer::Senior, "grilla", -1);
    Kernel::CastleCraftLayout layout{};
    const Ui::Rect art =
        window.value_or(Ui::Rect{layout.window.left - 3, layout.window.top, layout.window.width, layout.window.height});
    layout.window = {art.x + 3, art.y, art.width, art.height};
    if (grid)
        layout.grid = {grid->x - art.x, grid->y - art.y - 2, grid->width, grid->height};
    if (layout.window != ui.npcLayouts.castleCraft.window)
    {
        ui.npcWindowX = layout.window.left;
        ui.npcWindowY = layout.window.top;
    }
    ui.npcLayouts.castleCraft = layout;
}

Core::Expected<void, std::string> DrawTheSeniorWindow(Ui::GameHudContext& context, CastleSiegeState& castle,
                                                      std::int32_t tab)
{
    CastleSeniorView view;
    if (auto filled = CastleDraw::FillTheSenior(context, castle.senior, castle.data, tab, view, castle.windowPorts);
        !filled.HasValue())
        return filled;
    if (!ShownByADocument(castle, CastleLayer::Senior, {.senior = &view}))
        return {};
    LeaveTheBatch(context.sprites, view);
    if (view.page == "mezcla" && castle.windowPorts->zone)
        TakeTheCraftsLayout(context.world.GameUi(), *castle.windowPorts);
    return {};
}

Core::Expected<void, std::string> DrawTheHuntWindow(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    CastleHuntView view;
    if (auto filled = CastleDraw::FillTheHunt(context, castle.huntZone, view, castle.windowPorts); !filled.HasValue())
        return filled;
    if (view.mode.empty())
        return {};
    if (ShownByADocument(castle, CastleLayer::Hunt, {.hunt = &view}))
        LeaveTheBatch(context.sprites, view.buttons[3], view.closeHelp.shown);
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheCastleWindows(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    const auto& delegated = context.world.Panels().delegated;
    if (delegated.castleSiege == 0 && delegated.castleSiegeList == 0 && delegated.secondCastleSiege == 0)
        return {};
    if (delegated.castleSiege != 0)
    {
        if (auto drawn = DrawTheRegistrationWindow(context, castle); !drawn.HasValue())
            return drawn;
    }
    if (delegated.castleSiegeList != 0)
    {
        if (auto drawn = DrawTheSeniorWindow(context, castle, delegated.castleSiegeListMode); !drawn.HasValue())
            return drawn;
    }
    if (delegated.secondCastleSiege != 0)
        return DrawTheHuntWindow(context, castle);
    return {};
}
} // namespace Client::CastleSiege
