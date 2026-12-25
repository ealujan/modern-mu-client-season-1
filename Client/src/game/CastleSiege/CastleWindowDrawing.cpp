#include <vector>
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "CastleSiege/CastleViewDrawing.h"
#include "CastleSiege/CastleWindowDrawing.h"
#include "CastleSiege/CastleWindowView.h"
#include "Core/Windows1252.h"
#include "Render/Text/TextLayout.h"
#include "Ui/BoxedText.h"
#include "Ui/HelpView.h"
#include "Ui/OldControlViews.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"
#include "Math/Ftol.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege
{
void CastleDraw::Center(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                        std::int32_t width)
{
    // 0x5542f0(x, y, text, box, 2, 0) with FLD rx, FMUL width (float) and _ftol, unlike the integer DIV of the old
    // 0x554180 windows; it does not measure.
    const auto box = Math::OriginalFtolLow(static_cast<double>(Render::RatioX(context.sprites.Screen())) *
                                           static_cast<double>(static_cast<float>(width)))
                         .value_or(0);
    Ui::WindowDrawing::DrawInBoxWithoutMeasure(context, x, y, text, box);
}

Core::Expected<void, std::string> CastleDraw::Text(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                   std::uint32_t address, std::int32_t width)
{
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    CastleSiege::CastleDraw::Center(context, x, y, text.Value(), width);
    return {};
}

Core::Expected<void, std::string> CastleDraw::Button(Ui::GameHudContext& context, Ui::OldButton& button, std::int32_t x,
                                                     std::int32_t y, std::uint32_t label, std::int32_t state)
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
    Ui::DrawTheOldButton({.sprites = context.sprites,
                          .text = context.text,
                          .dcFont = context.hud.dcFont,
                          .textColors = context.hud.textColors},
                         button, {.mouseX = context.mouse.x, .mouseY = context.mouse.y});
    return {};
}

Core::Expected<void, std::string> CastleDraw::Back(Ui::GameHudContext& context, std::int32_t x, std::uint32_t title)
{
    context.sprites.SetColor({1, 1, 1, 1});
    context.sprites.SetBlend(Render::BlendMode::Opaque);
    Ui::WindowDrawing::DrawTheWindowBack(context.sprites, x, 0);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    context.hud.textColors = {.text = Render::PackedColor{0xffffffffu}};
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    return CastleSiege::CastleDraw::Text(context, x, 15, title);
}

Core::Expected<void, std::string> CastleDraw::Close(Ui::GameHudContext& context, std::int32_t x)
{
    if (Ui::WindowDrawing::DrawTheCloseButton(context, x, 0))
    {
        auto help = CastleUi::Text(context.texts, 0x7706814);
        if (!help.HasValue())
            return Core::Unexpected(std::move(help).Error());
        Ui::WindowDrawing::DrawTheCloseHelp(context, x, 0, help.Value());
    }
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    context.sprites.SetColor({1, 1, 1, 1});
    return {};
}

namespace CastleDraw
{
Ui::BoxedText Boxed(Ui::GameHudContext& context, std::string_view bytes, std::int32_t width)
{
    const auto box = Math::OriginalFtolLow(static_cast<double>(Render::RatioX(context.sprites.Screen())) *
                                           static_cast<double>(static_cast<float>(width)))
                         .value_or(0);
    Ui::BoxedText text{.text = Core::DecodeWindows1252(bytes)};
    if (bytes.empty() && box == 0)
        return text;
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, context.hud.dcFont, bytes, box);
    text.boxed = true;
    text.column = -placed.textColumn;
    text.width = placed.width;
    return text;
}

void AddLine(Ui::GameHudContext& context, std::vector<CastleTextView>& lines, std::string_view slot, std::int32_t top,
             std::string_view bytes)
{
    const bool bold = context.hud.dcFont == Render::Text::FontKind::Bold;
    lines.push_back({.text = Boxed(context, bytes),
                     .kind = bold ? "titulo" : "normal",
                     .slot = std::string(slot),
                     .left = 450,
                     .top = top});
}

Core::Expected<void, std::string> AddText(Ui::GameHudContext& context, std::vector<CastleTextView>& lines,
                                          std::string_view slot, std::int32_t top, std::uint32_t address)
{
    auto text = CastleUi::Text(context.texts, address);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddLine(context, lines, slot, top, text.Value());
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
                                   .text = context.text,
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

Core::Expected<void, std::string> FillClose(Ui::GameHudContext& context, std::int32_t x, Ui::HelpView& help)
{
    // DrawTheCloseButton's square: 24 at (x + 25, 395).
    if (Ui::WindowDrawing::MouseInSquare(context, static_cast<float>(x + 25), 395.0f, 24.0f))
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
Core::Expected<void, std::string> DrawTheRegistrationWindow(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    CastleRegistrationView view;
    if (auto filled = CastleDraw::FillTheRegistration(context, castle.registration, view); !filled.HasValue())
        return filled;
    if (castle.windowPorts != nullptr && castle.windowPorts->show)
        castle.windowPorts->show(CastleLayer::Registration, {.registration = &view});
    else
        DrawTheRegistration(context, view);
    return {};
}

Core::Expected<void, std::string> DrawTheHuntWindow(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    CastleHuntView view;
    if (auto filled = CastleDraw::FillTheHunt(context, castle.huntZone, view); !filled.HasValue())
        return filled;
    if (view.mode.empty())
        return {};
    if (castle.windowPorts != nullptr && castle.windowPorts->show)
        castle.windowPorts->show(CastleLayer::Hunt, {.hunt = &view});
    else
        DrawTheHunt(context, view);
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
        if (auto drawn = CastleDraw::Senior(context, castle.senior, castle.data, delegated.castleSiegeListMode);
            !drawn.HasValue())
            return drawn;
    }
    if (delegated.secondCastleSiege != 0)
        return DrawTheHuntWindow(context, castle);
    return {};
}
} // namespace Client::CastleSiege
