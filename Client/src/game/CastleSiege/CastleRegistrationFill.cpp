#include "CastleSiege/CastleWindowDrawing.h"

#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Crt/SprintfFormat.h"
#include "Render/Text/FontSet.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/Widget.h"
#include "Ui/OldControls.h"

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
constexpr std::int32_t ContentTop = 105;

Core::Expected<void, std::string> Date(Ui::GameHudContext& context, CastleRegistrationView& view, std::string_view slot,
                                       std::int32_t top, std::uint32_t address, const CastleSiege::SiegeDate& date)
{
    return AddFormatted(context, view.lines, slot, top, address, static_cast<std::uint32_t>(date.year),
                        static_cast<std::uint32_t>(date.rest[0]), static_cast<std::uint32_t>(date.rest[1]),
                        static_cast<std::uint32_t>(date.rest[2]), static_cast<std::uint32_t>(date.rest[3]));
}

// 0x64bd10.
Core::Expected<void, std::string>
StatePage(Ui::GameHudContext& context, const CastleSiege::SiegeRegistrationWindow& window, CastleRegistrationView& view)
{
    view.page = "estado";
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    if (auto date = Date(context, view, "inicio", ContentTop + 20, 0x772d658, window.dates[0]); !date.HasValue())
        return date;
    if (auto date = Date(context, view, "fin", ContentTop + 34, 0x772d784, window.dates[1]); !date.HasValue())
        return date;
    constexpr std::array<std::uint32_t, 9> States{0x772d9dc, 0x772db08, 0x772dc34, 0x772dd60, 0x772de8c,
                                                  0x772dfb8, 0x772e0e4, 0x772e210, 0x772e33c};
    std::uint32_t state = 0;
    if (window.state >= 1 && window.state <= 9)
        state = States[static_cast<std::size_t>(window.state - 1)];
    else if (window.state == -1 || window.state == 0)
        state = 0x772d8b0;
    if (state != 0)
    {
        if (auto text = AddText(context, view.lines, "estado", ContentTop + 48, state); !text.HasValue())
            return text;
    }
    if (window.state >= 7)
        return {};
    if (auto text = AddText(context, view.lines, "proximo", ContentTop + 83, 0x772e468); !text.HasValue())
        return text;
    if (auto date = Date(context, view, "proximo-fecha", ContentTop + 97, 0x772e594, window.dates[2]); !date.HasValue())
        return date;
    return AddFormatted(context, view.lines, "restante", ContentTop + 132, 0x7725318, window.remaining / 3600,
                        (window.remaining % 3600) / 60, window.remaining % 60);
}

Core::Expected<void, std::string> RegisterTheGuild(Ui::GameHudContext& context,
                                                   CastleSiege::SiegeRegistrationWindow& window,
                                                   CastleRegistrationView& view, const CastlePorts* ports)
{
    const auto post = context.world.Hero().guildStatus;
    if (post != CastleUi::Master)
        return AddText(context, view.lines, "aviso", ContentTop + 20, 0x771dcbc);
    if (window.registered != 0)
        return AddText(context, view.lines, "aviso", ContentTop + 20, 0x772e6c0);
    auto names = CastleUi::GuildNames(context.world);
    if (!names.HasValue())
        return Core::Unexpected(std::move(names).Error());
    const std::string_view owner(reinterpret_cast<const char*>(window.ownerGuild.data()));
    const bool owns = !names.Value().first.empty() && !owner.empty() && names.Value().first == owner;
    view.page = "inscripcion";
    const Ui::Point at =
        PlaceTheButton(ports, CastleLayer::Registration, {.registration = &view}, window.button,
                       CastleButtonId::Register, ButtonAt(Left + 70, ContentTop + 10, CastleSiege::CastleWideButton));
    return FillButton(context, window.button, CastleButtonId::Register, at.x, at.y, 0x7726380,
                      owns ? CastleUi::Disabled : 0, view.button);
}

Core::Expected<void, std::string> RegisterTheMarks(Ui::GameHudContext& context,
                                                   CastleSiege::SiegeRegistrationWindow& window,
                                                   CastleRegistrationView& view, const CastlePorts* ports)
{
    if (window.registered != 1)
        return AddText(context, view.lines, "aviso", ContentTop + 20, 0x772c014);
    view.page = "marcas";
    if (auto text = AddText(context, view.lines, "marcas", ContentTop + 20, 0x77264ac); !text.HasValue())
        return text;
    const auto count = CastleUi::CountMarks(context.world, context.random, context.ownRecordDepth);
    if (auto text = AddFormatted(context, view.lines, "propias", ContentTop + 50, 0x77265d8, count); !text.HasValue())
        return text;
    if (auto text = AddFormatted(context, view.lines, "inscriptas", ContentTop + 64, 0x7726704, window.marks);
        !text.HasValue())
        return text;
    const Ui::Point at =
        PlaceTheButton(ports, CastleLayer::Registration, {.registration = &view}, window.button,
                       CastleButtonId::Register, ButtonAt(Left + 70, ContentTop + 94, CastleSiege::CastleWideButton));
    return FillButton(context, window.button, CastleButtonId::Register, at.x, at.y, 0x7726830,
                      count < 1 ? CastleUi::Disabled : 0, view.button);
}

// The one line of a state without an action.
std::uint32_t NoticeOfState(std::int32_t state)
{
    switch (state)
    {
    case -1:
    case 0:
        return 0x772d8b0;
    case 2:
        return 0x772e7ec;
    case 5:
        return 0x772de8c;
    case 6:
        return 0x772dfb8;
    case 7:
        return 0x772e0e4;
    case 8:
        return 0x7726bb4;
    case 9:
        return 0x772e33c;
    default:
        return 0;
    }
}

// 0x64c840.
Core::Expected<void, std::string> RegisterPage(Ui::GameHudContext& context,
                                               CastleSiege::SiegeRegistrationWindow& window,
                                               CastleRegistrationView& view, const CastlePorts* ports)
{
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    view.page = "aviso";
    if (window.state == 1)
        return RegisterTheGuild(context, window, view, ports);
    if (window.state == 3)
        return RegisterTheMarks(context, window, view, ports);
    if (window.state == 4)
    {
        Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
        if (auto text = AddText(context, view.lines, "aviso", ContentTop + 20, 0x772695c); !text.HasValue())
            return text;
        return AddText(context, view.lines, "aviso-2", ContentTop + 34, 0x7726a88);
    }
    const std::uint32_t text = NoticeOfState(window.state);
    if (text == 0)
        return {};
    if (window.state == 8)
        Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    return AddText(context, view.lines, "aviso", ContentTop + 20, text);
}

// The list's base is its bottom left corner (rectMode 2): the zone gives its box.
void PlaceTheList(const CastlePorts* ports, const CastleRegistrationView& view, Ui::OldList& list)
{
    auto& base = list.base;
    const Ui::Rect box =
        Placed(ports, CastleLayer::Registration, {.registration = &view}, "lista", -1, CastleSiege::CastleGuildListBox);
    base.x = box.x;
    base.y = box.y + box.height;
    base.width = box.width;
    base.height = box.height;
}

// 0x64d190.
Core::Expected<void, std::string> ListPage(Ui::GameHudContext& context, CastleSiege::SiegeRegistrationWindow& window,
                                           CastleRegistrationView& view, const CastlePorts* ports)
{
    view.page = "lista";
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    if (window.state == 1 || window.state == 3)
    {
        PlaceTheList(ports, view, window.siegeGuildList);
        if (auto list = FillTheGuildList(context, window, false, view); !list.HasValue())
            return list;
    }
    else if (window.state == 5 || window.state == 6)
    {
        PlaceTheList(ports, view, window.registeredGuildList);
        if (auto list = FillTheGuildList(context, window, true, view); !list.HasValue())
            return list;
    }
    else if (window.state == 8)
    {
        if (auto text = AddText(context, view.lines, "aviso", ContentTop + 20, 0x7726bb4); !text.HasValue())
            return text;
    }
    const auto post = context.world.Hero().guildStatus;
    const bool enabled = window.registered == 1 && window.state > 0 && window.state < 4 && post == CastleUi::Master;
    const Ui::Point at =
        PlaceTheButton(ports, CastleLayer::Registration, {.registration = &view}, window.button,
                       CastleButtonId::Register, ButtonAt(Left + 70, ContentTop + 262, CastleSiege::CastleWideButton));
    return FillButton(context, window.button, CastleButtonId::Register, at.x, at.y, 0x772e918,
                      enabled ? 0 : CastleUi::Disabled, view.button);
}

Core::Expected<void, std::string> RegistrationTabs(Ui::GameHudContext& context,
                                                   const CastleSiege::SiegeRegistrationWindow& window,
                                                   CastleRegistrationView& view)
{
    constexpr std::array<std::uint32_t, 3> Labels{0x77272bc, 0x7726380, 0x77273e8};
    for (std::int32_t tab = 0; tab < 3; ++tab)
    {
        const auto label = tab == 1 && window.state != 1 ? 0x7726830u : Labels[static_cast<std::size_t>(tab)];
        auto text = CastleUi::Text(context.texts, label);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        view.tabs[static_cast<std::size_t>(tab)] = {.label = Boxed(context, text.Value(), 54),
                                                    .kind = window.tab == tab ? "elegida" : "normal"};
    }
    return {};
}

// 0x64d860's two names over the tabs, with the text for an owner the server did not name.
Core::Expected<void, std::string>
Owners(Ui::GameHudContext& context, const CastleSiege::SiegeRegistrationWindow& window, CastleRegistrationView& view)
{
    std::string unknown;
    if (window.ownerMaster[0] == 0 || window.ownerGuild[0] == 0)
    {
        auto text = CastleUi::Text(context.texts, 0x7720cc8);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        unknown = std::move(text).Value();
    }
    const std::string_view master = window.ownerMaster[0] == 0
                                        ? std::string_view(unknown)
                                        : std::string_view(reinterpret_cast<const char*>(window.ownerMaster.data()));
    const std::string_view guild = window.ownerGuild[0] == 0
                                       ? std::string_view(unknown)
                                       : std::string_view(reinterpret_cast<const char*>(window.ownerGuild.data()));
    auto masterFormat = CastleUi::Text(context.texts, 0x7727064);
    if (!masterFormat.HasValue())
        return Core::Unexpected(std::move(masterFormat).Error());
    view.master = Boxed(context, Crt::Sprintf(masterFormat.Value(), master));
    auto guildFormat = CastleUi::Text(context.texts, 0x7727190);
    if (!guildFormat.HasValue())
        return Core::Unexpected(std::move(guildFormat).Error());
    view.guild = Boxed(context, Crt::Sprintf(guildFormat.Value(), guild));
    return {};
}
} // namespace

// 0x64d860.
Core::Expected<void, std::string> FillTheRegistration(Ui::GameHudContext& context,
                                                      CastleSiege::SiegeRegistrationWindow& window,
                                                      CastleRegistrationView& view, const CastlePorts* ports)
{
    window.x = Left;
    window.y = 0;
    window.right = 770;
    window.bottom = 300;
    if (auto back = FillBack(context, 0x7726f38, view.title); !back.HasValue())
        return back;
    if (auto owners = Owners(context, window, view); !owners.HasValue())
        return owners;
    if (auto tabs = RegistrationTabs(context, window, view); !tabs.HasValue())
        return tabs;
    Core::Expected<void, std::string> page;
    if (window.tab == 0)
        page = StatePage(context, window, view);
    else if (window.tab == 1)
        page = RegisterPage(context, window, view, ports);
    else if (window.tab == 2)
        page = ListPage(context, window, view, ports);
    if (!page.HasValue())
        return page;
    const Ui::Rect close =
        Placed(ports, CastleLayer::Registration, {.registration = &view}, "cerrar", -1,
               {.x = Left + 25, .y = CastleUi::CloseY, .width = CastleUi::CloseSize, .height = CastleUi::CloseSize});
    return FillClose(context, close, view.closeHelp);
}
} // namespace Client::CastleSiege::CastleDraw
