#include "CastleSiege/SiegeBattleUi.h"

#include "Core/Expected.h"
#include "Protocol/CastleSiege/SiegeControls.h"
#include "Ui/GameKeys.h"
#include "Ui/OldWindowRuntime.h"
#include "Ui/GameUiContext.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "CastleSiege/SiegePanelState.h"
#include "Math/Ftol.h"
#include "CastleSiege/CastleSiegeState.h"

#include <cstdint>
#include <bit>
#include <string>

namespace Client::CastleSiege
{
namespace
{
constexpr std::int32_t MapInsetX = 23;
constexpr std::int32_t MapInsetY = 45;
constexpr std::int32_t MapSize = 128;
constexpr std::int32_t RowStride = 17;
constexpr std::uint8_t NoCommand = 3;

bool Inside(std::int32_t x, std::int32_t y, std::int32_t left, std::int32_t top, std::int32_t width,
            std::int32_t height)
{
    return left <= x && x <= left + width && top <= y && y <= top + height;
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
bool StepBase(const Ui::GameUiContext& context, CastleSiege::SiegePanelState& panel)
{
    // 0x40f6df..0x40f6f6: first 0x6578e0; only without another's field/focus does it check and consume Tab.
    if (!Ui::GameTextInputBusy(context.world) && Ui::OldWindowKeyEdge(context.world.GameUi(), context.input, 9))
        panel.visible ^= 1;
    if (panel.visible == 0)
        return false;
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    if (panel.x < x && x <= panel.x + 151 && panel.y < y && y < panel.y + 173)
        context.world.GameUi().mouseOnUi = 1;
    if (!context.world.Mouse().pendingClick)
        return true;
    if (Inside(x, y, panel.x + 127, panel.y + 13, 24, 22))
    {
        panel.page = std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(panel.page) + 1u);
        if (panel.page >= 3)
            panel.page = 1;
        else if (panel.page < 1)
            panel.page = 2;
    }
    else
    {
        if (!Inside(x, y, panel.x + 5, panel.y + 28, 38, 16))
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

// 0x41066f..0x4107df: pick a row and one of its three orders. The right button on a row returns without consuming it.
bool ChooseCommand(const Ui::GameUiContext& context, CastleSiege::SiegePanelState& panel)
{
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    for (std::uint8_t row = 0; row < 7; ++row)
    {
        if (!Inside(x, y, panel.x + 3, panel.y + 49 + RowStride * row, 19, 18))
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
    if (panel.selected == 0 || panel.command != NoCommand)
        return true;
    std::int32_t top = panel.y + 54 + (panel.selected - 1) * RowStride - 5;
    if (panel.selected == 6)
        top -= 18;
    else if (panel.selected == 7)
        top -= 36;
    for (std::uint8_t command = 0; command < 3; ++command)
    {
        if (Inside(x, y, panel.x + 22, top + command * 18, 30, 18))
        {
            panel.command = command;
            ConsumeLeft(context.world);
            break;
        }
    }
    return true;
}

Core::Expected<void, std::string> PlaceCommand(const Ui::GameUiContext& context, CastleSiege::SiegePanelState& panel)
{
    if (!Inside(context.mouseX, context.mouseY, panel.x + MapInsetX, panel.y + MapInsetY, MapSize, MapSize) ||
        panel.selected == 0 || panel.selected >= 8 || panel.command == NoCommand)
        return {};
    if (context.world.Mouse().pendingClick)
    {
        // 0x41085e..0x4108a3: map coordinates, truncated by _ftol and then to the low byte.
        const double x = static_cast<double>(panel.offsetX + context.mouseX) - static_cast<double>(panel.x + MapInsetX);
        const double y = static_cast<double>(panel.offsetY + context.mouseY) - static_cast<double>(panel.y + MapInsetY);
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
    if (!castle.siegePanelKind || !StepBase(context, castle.siegePanel))
        return {};
    if (*castle.siegePanelKind != 2 || (!context.world.Mouse().pendingClick && !context.world.GameUi().rightClick))
        return {};
    if (!ChooseCommand(context, castle.siegePanel))
        return {};
    return PlaceCommand(context, castle.siegePanel);
}
} // namespace Client::CastleSiege
