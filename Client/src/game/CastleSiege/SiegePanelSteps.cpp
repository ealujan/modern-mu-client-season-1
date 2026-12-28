#include "CastleSiege/SiegeBattleUi.h"

#include "Core/Expected.h"
#include "Protocol/CastleSiege/SiegeControls.h"
#include "Ui/GameKeys.h"
#include "Ui/OldWindowRuntime.h"
#include "Ui/GameUiContext.h"
#include "Kernel/WorldState.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "Ui/GameUiState.h"
#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/SiegePanelState.h"
#include "CastleSiege/SiegeView.h"
#include "Math/Ftol.h"
#include "CastleSiege/CastleSiegeState.h"

#include <cstddef>
#include <cstdint>
#include <bit>
#include <string>
#include <string_view>

namespace Client::CastleSiege
{
namespace
{
constexpr std::uint8_t NoCommand = 3;

// Every box of the panel's clicks takes its four edges.
bool Inside(std::int32_t x, std::int32_t y, const Ui::Rect& box)
{
    return box.x <= x && x <= box.x + box.width && box.y <= y && y <= box.y + box.height;
}
Ui::Rect Zone(const CastleSiegeState& castle, std::string_view zone, Ui::Rect original, int index = -1)
{
    return Ui::ZoneOr(castle.siegeZones.at(static_cast<std::size_t>(SiegeLayer::Panel)), zone, index, original);
}
void ConsumeLeft(Kernel::WorldState& world)
{
    world.Mouse().pendingClick = false;
    world.Mouse().leftHeld = false;
}
Core::Expected<void, std::string> SendCommand(const Ui::GameUiContext& context,
                                              const CastleSiege::SiegePanelState& panel)
{
    if (context.requests == nullptr)
        return Core::Unexpected(std::string("0x4108a7: sin cable para la orden del minimapa"));
    context.requests->SendGamePacket(
        Protocol::CastleSiege::WriteCommand(panel.selected, panel.targetX, panel.targetY, panel.command));
    return {};
}

// 0x40f6d0: the same prefix of the three vtables.
bool StepBase(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    CastleSiege::SiegePanelState& panel = castle.siegePanel;
    // 0x40f6df..0x40f6f6: first 0x6578e0; only without another's field/focus does it check and consume Tab.
    if (!Ui::GameTextInputBusy(context.world) && Ui::OldWindowKeyEdge(context.world.GameUi(), context.input, 9))
        panel.visible ^= 1;
    if (panel.visible == 0)
        return false;
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    const Ui::Rect whole = Zone(castle, "panel", SiegePanelBox(panel.x, panel.y));
    if (whole.x < x && x <= whole.x + whole.width && whole.y < y && y < whole.y + whole.height)
        context.world.GameUi().mouseOnUi = 1;
    if (!context.world.Mouse().pendingClick)
        return true;
    if (Inside(x, y, Zone(castle, "zoom", SiegeZoomBox(panel.x, panel.y))))
    {
        panel.page = std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(panel.page) + 1u);
        if (panel.page >= 3)
            panel.page = 1;
        else if (panel.page < 1)
            panel.page = 2;
    }
    else
    {
        if (!Inside(x, y, Zone(castle, "opacidad-clic", SiegeOpacityBox(panel.x, panel.y))))
            return true;
        const double sum = static_cast<double>(panel.alpha) + static_cast<double>(0.1f);
        panel.alpha = static_cast<float>(sum);
        if (sum > static_cast<double>(1.1f))
            panel.alpha = 0.5f;
        // 0x40f81a..0x40f827: FCOMP sets C0 also if the result is unordered; in both cases it goes back to 1.
        else if (!(sum >= 0.5))
            panel.alpha = 1.0f;
    }
    ConsumeLeft(context.world);
    return true;
}

// The menu's order under the mouse. Until the panel shows the menu of the chosen row, its boxes are the original's.
void ChooseOrder(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    CastleSiege::SiegePanelState& panel = castle.siegePanel;
    for (std::uint8_t command = 0; command < 3; ++command)
    {
        const Ui::Rect original = SiegeOrderBox(panel.x, panel.y, SiegeMenuTop(panel.selected), command);
        const Ui::Rect box = panel.menuRow == panel.selected ? Zone(castle, "orden", original, command) : original;
        if (Inside(context.mouseX, context.mouseY, box))
        {
            panel.command = command;
            ConsumeLeft(context.world);
            return;
        }
    }
}

// 0x41066f..0x4107df: pick a row and one of its three orders. The right button on a row returns without consuming it.
bool ChooseCommand(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    CastleSiege::SiegePanelState& panel = castle.siegePanel;
    for (std::uint8_t row = 0; row < 7; ++row)
    {
        const Ui::Rect box = Zone(castle, "fila", SiegeRowBox(panel.x, panel.y, row), row);
        if (!Inside(context.mouseX, context.mouseY, box))
            continue;
        panel.command = NoCommand;
        if (context.world.GameUi().rightClick)
        {
            panel.selected = 0;
            return false;
        }
        panel.selected = static_cast<std::uint8_t>(row + 1);
        break;
    }
    if (panel.selected != 0 && panel.command == NoCommand)
        ChooseOrder(context, castle);
    return true;
}

Core::Expected<void, std::string> PlaceCommand(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    CastleSiege::SiegePanelState& panel = castle.siegePanel;
    // The map's side is its scale: a skin moves the box and does not resize it.
    Ui::Rect map = Zone(castle, "mapa", SiegeMapBox(panel.x, panel.y));
    map.width = map.height = SiegeMapSide;
    if (!Inside(context.mouseX, context.mouseY, map) || panel.selected == 0 || panel.selected >= 8 ||
        panel.command == NoCommand)
        return {};
    if (context.world.Mouse().pendingClick)
    {
        // 0x41085e..0x4108a3: map coordinates, truncated by _ftol and then to the low byte.
        const double x = static_cast<double>(panel.offsetX + context.mouseX) - static_cast<double>(map.x);
        const double y = static_cast<double>(panel.offsetY + context.mouseY) - static_cast<double>(map.y);
        panel.targetX = static_cast<std::uint8_t>(Math::OriginalFtolLow(x * panel.page).value_or(0));
        panel.targetY = static_cast<std::uint8_t>(Math::OriginalFtolLow(256.0 - y * panel.page).value_or(0));
        panel.targetTtl = 100;
        if (auto sent = SendCommand(context, panel); !sent.HasValue())
            return sent;
        panel.command = NoCommand;
        panel.selected = 0;
        ConsumeLeft(context.world);
        return {};
    }
    if (context.world.GameUi().rightClick)
    {
        panel.command = NoCommand;
        panel.targetX = 0;
        panel.targetY = 0;
        if (auto sent = SendCommand(context, panel); !sent.HasValue())
            return sent;
        panel.selected = 0;
        context.world.GameUi().rightClick = false;
        context.world.GameUi().rightDown = false;
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> StepTheBattlePanel(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    if (!castle.siegePanelKind || !StepBase(context, castle))
        return {};
    if (*castle.siegePanelKind != 2 || (!context.world.Mouse().pendingClick && !context.world.GameUi().rightClick))
        return {};
    if (!ChooseCommand(context, castle))
        return {};
    return PlaceCommand(context, castle);
}
} // namespace Client::CastleSiege
