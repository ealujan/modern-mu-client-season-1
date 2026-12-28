#include "CastleSiege/CastleWindowDrawing.h"

#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/WorldState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/Widget.h"
#include "Ui/ZenText.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Crt/SprintfFormat.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege::CastleDraw
{
namespace
{
constexpr std::int32_t Left = 450;
constexpr Render::PackedColor SufficientMoney{0xff64ffffu};
constexpr Render::PackedColor InsufficientMoney{0xff3264ffu};

Core::Expected<void, std::string> MoneyLine(Ui::GameHudContext& context, CastleHuntView& view, std::string_view slot,
                                            std::int32_t top, std::uint32_t text, std::uint32_t value)
{
    return AddFormatted(context, view.lines, slot, top, text, std::string_view(Ui::FormatZen(value)));
}

// The gate's notes, the checkbox's label and the price in force.
Core::Expected<void, std::string> AdminTop(Ui::GameHudContext& context, const CastleSiege::HuntZoneWindow& window,
                                           CastleHuntView& view)
{
    if (auto line = AddText(context, view.lines, "cabeza", 55, 0x7732158); !line.HasValue())
        return line;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    constexpr std::array<std::uint32_t, 3> Lines{0x77340fc, 0x7734228, 0x7734354};
    constexpr std::array<std::string_view, 3> Slots{"nota-1", "nota-2", "nota-3"};
    for (std::size_t i = 0; i < Lines.size(); ++i)
        if (auto line = AddText(context, view.lines, Slots[i], 75 + static_cast<std::int32_t>(i) * 10, Lines[i]);
            !line.HasValue())
            return line;
    view.allowed = window.allowed != 0;
    auto label = CastleUi::Text(context.texts, 0x7732284);
    if (!label.HasValue())
        return Core::Unexpected(std::move(label).Error());
    view.lines.push_back({.text = {.text = Core::DecodeWindows1252(label.Value())},
                          .kind = "normal",
                          .slot = "casilla",
                          .left = 505,
                          .top = 115});
    Ui::WindowDrawing::KeepTheMeasure(context, label.Value(), 0);
    auto fee = CastleUi::Text(context.texts, 0x7732734);
    if (!fee.HasValue())
        return Core::Unexpected(std::move(fee).Error());
    const std::string price = Crt::Sprintf(fee.Value(), std::string_view(Ui::FormatZen(window.fee)));
    view.fee = Core::DecodeWindows1252(price);
    Ui::WindowDrawing::KeepTheMeasure(context, price, 0);
    return {};
}

// 0x5542f0(..., 0, 4, 0): the price being edited and the unit, right-aligned at x=540 and x=550, without the measure
// that 0x554180 keeps.
Core::Expected<void, std::string> EditedPrice(Ui::GameHudContext& context, const CastleSiege::HuntZoneWindow& window,
                                              CastleHuntView& view)
{
    const auto edited = Ui::FormatZen(static_cast<std::uint32_t>(window.editedFee));
    view.edited = Core::DecodeWindows1252(edited);
    view.editedLeft =
        Render::Text::EndingAt(540, context.measure.Measure(context.hud.dcFont, edited), context.sprites.Screen());
    auto zen = CastleUi::Text(context.texts, 0x76cd85c);
    if (!zen.HasValue())
        return Core::Unexpected(std::move(zen).Error());
    view.unit = Core::DecodeWindows1252(zen.Value());
    view.unitLeft =
        Render::Text::EndingAt(550, context.measure.Measure(context.hud.dcFont, zen.Value()), context.sprites.Screen());
    return {};
}

Core::Expected<void, std::string> Admin(Ui::GameHudContext& context, CastleSiege::HuntZoneWindow& window,
                                        CastleHuntView& view, const CastlePorts* ports)
{
    view.mode = "administrador";
    const CastleViews views{.hunt = &view};
    const auto place = [&](Ui::OldButton& button, CastleButtonId id, const Ui::Rect& original)
    { return PlaceTheButton(ports, CastleLayer::Hunt, views, button, id, original); };
    if (auto top = AdminTop(context, window, view); !top.HasValue())
        return top;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    if (auto line = AddText(context, view.lines, "precio", 163, 0x77323b0); !line.HasValue())
        return line;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    if (auto price = EditedPrice(context, window, view); !price.HasValue())
        return price;
    const Ui::Point up =
        place(window.plus, CastleButtonId::HuntPlus, ButtonAt(570, 183, CastleSiege::CastleArrowButton));
    if (auto plus = FillButton(context, window.plus, CastleButtonId::HuntPlus, up.x, up.y, 0, window.plus.base.state,
                               view.buttons[1]);
        !plus.HasValue())
        return plus;
    const Ui::Point down =
        place(window.minus, CastleButtonId::HuntMinus, ButtonAt(570, 203, CastleSiege::CastleArrowButton));
    if (auto minus = FillButton(context, window.minus, CastleButtonId::HuntMinus, down.x, down.y, 0,
                                window.minus.base.state, view.buttons[2]);
        !minus.HasValue())
        return minus;
    const Ui::Point done =
        place(window.commit, CastleButtonId::HuntCommit, ButtonAt(520, 228, CastleSiege::CastleWideButton));
    if (auto commit = FillButton(context, window.commit, CastleButtonId::HuntCommit, done.x, done.y, 0x7733b20,
                                 window.commit.base.state, view.buttons[0]);
        !commit.HasValue())
        return commit;
    context.hud.textColors = {.text = Render::PackedColor{0xffffffffu}};
    if (auto line = MoneyLine(context, view, "maximo", 253, 0x77324dc, static_cast<std::uint32_t>(window.max));
        !line.HasValue())
        return line;
    if (auto line = AddText(context, view.lines, "paso-titulo", 266, 0x7732608); !line.HasValue())
        return line;
    if (auto line = MoneyLine(context, view, "paso", 279, 0x77339f4, static_cast<std::uint32_t>(window.step));
        !line.HasValue())
        return line;
    const Ui::Point in =
        place(window.enter, CastleButtonId::HuntEnter, ButtonAt(520, 329, CastleSiege::CastleWideButton));
    return FillButton(context, window.enter, CastleButtonId::HuntEnter, in.x, in.y, 0x7731ca8, window.enter.base.state,
                      view.buttons[3]);
}

Core::Expected<void, std::string> Closed(Ui::GameHudContext& context, CastleSiege::HuntZoneWindow& window,
                                         CastleHuntView& view, const CastlePorts* ports)
{
    view.mode = "cerrada";
    constexpr std::array<std::uint32_t, 4> Lines{0x7734480, 0x77346d8, 0x7734804, 0x7734930};
    constexpr std::array<std::string_view, 4> Slots{"cerrada-1", "cerrada-2", "cerrada-3", "cerrada-4"};
    for (std::size_t i = 0; i < Lines.size(); ++i)
        if (auto line = AddText(context, view.lines, Slots[i], 55 + static_cast<std::int32_t>(i) * 10, Lines[i]);
            !line.HasValue())
            return line;
    const Ui::Point at = PlaceTheButton(ports, CastleLayer::Hunt, {.hunt = &view}, window.enter,
                                        CastleButtonId::HuntEnter, ButtonAt(520, 105, CastleSiege::CastleWideButton));
    auto button = FillButton(context, window.enter, CastleButtonId::HuntEnter, at.x, at.y, 0x7731ca8,
                             CastleUi::Disabled, view.buttons[3]);
    window.enter.base.state = 0; // The draw clears the button only while it paints it.
    return button;
}

Core::Expected<void, std::string> Visitor(Ui::GameHudContext& context, CastleSiege::HuntZoneWindow& window,
                                          CastleHuntView& view, const CastlePorts* ports)
{
    if (window.allowed == 0)
        return Closed(context, window, view, ports);
    view.mode = "visitante";
    const auto amount = Ui::FormatZen(window.fee);
    bool enough = false;
    {
        const Models::LogicalAccess access(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        enough = context.world.OwnCharacter().zen >= window.fee;
        context.hud.textColors.text = enough ? SufficientMoney : InsufficientMoney;
    }
    if (auto line = AddFormatted(context, view.lines, "precio", 55, 0x7734a5c, std::string_view(amount));
        !line.HasValue())
        return line;
    view.lines.back().kind = enough ? "alcanza" : "no-alcanza";
    context.hud.textColors = {.text = Render::PackedColor{0xffffffffu}};
    if (auto line = AddText(context, view.lines, "entrada-1", 65, 0x7734b88); !line.HasValue())
        return line;
    if (auto line = AddText(context, view.lines, "entrada-2", 75, 0x7734cb4); !line.HasValue())
        return line;
    const Ui::Point at = PlaceTheButton(ports, CastleLayer::Hunt, {.hunt = &view}, window.enter,
                                        CastleButtonId::HuntEnter, ButtonAt(520, 95, CastleSiege::CastleWideButton));
    auto button = FillButton(context, window.enter, CastleButtonId::HuntEnter, at.x, at.y, 0x7731ca8,
                             window.enter.base.state, view.buttons[3]);
    window.enter.base.state = 0;
    return button;
}

Core::Expected<void, std::string> Simple(Ui::GameHudContext& context, CastleSiege::HuntZoneWindow& window,
                                         CastleHuntView& view, const CastlePorts* ports)
{
    if (auto line = AddText(context, view.lines, "entrada-1", 55, 0x7734b88); !line.HasValue())
        return line;
    const Ui::Point at = PlaceTheButton(ports, CastleLayer::Hunt, {.hunt = &view}, window.enter,
                                        CastleButtonId::HuntEnter, ButtonAt(520, 105, CastleSiege::CastleWideButton));
    return FillButton(context, window.enter, CastleButtonId::HuntEnter, at.x, at.y, 0x7731ca8, window.enter.base.state,
                      view.buttons[3]);
}
} // namespace

// 0x64a060.
Core::Expected<void, std::string> FillTheHunt(Ui::GameHudContext& context, CastleSiege::HuntZoneWindow& window,
                                              CastleHuntView& view, const CastlePorts* ports)
{
    if (window.mode == 0)
        return {};
    window.x = Left;
    window.y = 0;
    window.right = 770;
    window.bottom = 300;
    if (auto back = FillBack(context, 0x773202c, view.title); !back.HasValue())
        return back;
    view.mode = "simple";
    Core::Expected<void, std::string> body;
    if (window.mode == 3)
        body = Admin(context, window, view, ports);
    else if (window.mode == 2)
        body = Simple(context, window, view, ports);
    else if (window.mode == 1)
        body = Visitor(context, window, view, ports);
    if (!body.HasValue())
        return body;
    const Ui::Rect close =
        Placed(ports, CastleLayer::Hunt, {.hunt = &view}, "cerrar", -1,
               {.x = Left + 25, .y = CastleUi::CloseY, .width = CastleUi::CloseSize, .height = CastleUi::CloseSize});
    return FillClose(context, close, view.closeHelp);
}
} // namespace Client::CastleSiege::CastleDraw
