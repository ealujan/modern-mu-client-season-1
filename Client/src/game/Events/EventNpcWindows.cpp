#include "Events/EventNpcWindows.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Math/X87.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Events/EventChipWindow.h"
#include "Events/EventWindowDrawing.h"
#include "Events/EventWindowFill.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Chat/GameChat.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldState.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Kernel/CharacterClass.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Ui/GameUiState.h"
#include "Protocol/Session/Logout.h"
#include "Events/EventsTexts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Events
{
namespace
{
namespace Codes = Tables::ItemCodes;

using Result = Core::Expected<void, std::string>;
namespace Npc = EventNpcPlaces;

// 0x5e598c and 0x5e6082: the step checks x between 285 (0x6ba458) and 425 (0x6ba634), without the corner.
constexpr double StepLeft = 285.0;
constexpr double StepRight = 425.0;

// 0x5e5ab2, 0x5e5ae5 and 0x5e5b1d: too high, too low and no invitation; 0x5e6138: no cloak.
constexpr std::size_t TooHighText = Texts::UnderestimatingYourselfText;
constexpr std::size_t TooLowText = Texts::WantToDieSlowlyText;
constexpr std::size_t NoInvitationText = 677;
constexpr std::size_t NoCloakText = Texts::CloakOfAnotherLevelText;

// Devil Square's invitation (14/19) and Blood Castle's cloak (13/18).
constexpr Tables::ItemCode DevilsInvitation = Codes::DevilsInvitation;
constexpr Tables::ItemCode CloakOfInvisibility = Codes::InvisibilityCloak;
// What 0x5e5c8f and 0x5e62d9 add to the slot's place.
constexpr std::int32_t SquarePlaceBias = 0x18;
constexpr std::int32_t BridgePlaceBias = 0xc;
// 0x5e611a: bridge 7 also accepts the level 6 cloak.
constexpr std::int32_t LastBridge = 7;
constexpr std::int32_t LastBridgeSecondCloak = 6;

using Math::F32;
using Npc::LevelRange;

bool SecondClass(std::uint8_t characterClass)
{
    const Kernel::CharacterClass kind = Kernel::BaseClassOf(characterClass);
    return kind == Kernel::CharacterClass::MagicGladiator || kind == Kernel::CharacterClass::DarkLord;
}

Core::Expected<std::string_view, std::string> TextOf(const Tables::TextTable* texts, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(texts, index, where);
}

// 0x632e30 with a Text.bmd text.
Result MessageBoxOf(const Ui::GameUiContext& context, std::size_t index, std::string_view where)
{
    auto text = TextOf(context.texts, index, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Ui::OpenMessageBox(context.world.DialogBox(), context.world.Dialogs(), text.Value());
    return {};
}

bool InRow(const Ui::GameUiContext& context, double top, float height)
{
    const auto x = static_cast<double>(static_cast<float>(context.mouseX));
    const auto y = static_cast<double>(context.mouseY);
    return StepLeft <= x && x < StepRight && top <= y && y < top + static_cast<double>(height);
}

// 0x5e5978..0x5e5f2c.
Result StepTheDevilSquareWindow(const Ui::GameUiContext& context, const EventsState& events, Ui::PanelRegistry& panels)
{
    if (!context.world.Mouse().pendingClick)
        return {};
    std::optional<std::size_t> chosen;
    double top = static_cast<double>(F32(Npc::SquareTop));
    for (std::size_t square = 0; square < Npc::SquareCount && !chosen; ++square)
    {
        if (InRow(context, top, Npc::SquareHeight))
            chosen = square;
        top += Npc::SquareStep;
    }
    if (!chosen)
        return {};
    context.world.Mouse().pendingClick = false;
    if (context.world.Cursor().count != 0)
        return {};
    const std::size_t square = *chosen;
    const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    const std::int32_t level = context.world.OwnCharacter().level;
    const LevelRange& levels = events.devilSquareLevels[square];
    // 0x5e5a98..0x5e5af2: 0x65cae0(0x4000000, 0), 0x5be150 (without an item on the cursor, already checked, it does
    // nothing) and the notice.
    if (level > levels[1] || level < levels[0])
    {
        if (auto closed = panels.Close(Ui::InventoryPanel); !closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
        return MessageBoxOf(context, level > levels[1] ? TooHighText : TooLowText,
                            level > levels[1] ? "0x5e5ab7" : "0x5e5aea");
    }
    std::int32_t place = FindInventoryItem(context.world.Inventory(), DevilsInvitation, 0);
    if (place == -1)
        place = FindInventoryItem(context.world.Inventory(), DevilsInvitation, static_cast<std::int32_t>(square) + 1);
    if (place == -1)
        return MessageBoxOf(context, NoInvitationText, "0x5e5b22");
    return Chat::SendRaw(context.chat,
                         Protocol::Events::WriteDevilSquareEntry(static_cast<std::uint8_t>(square),
                                                                 static_cast<std::uint8_t>(place + SquarePlaceBias)),
                         "0x5e5d7e");
}

// 0x5e5f2e..0x5e650d.
Result StepTheBloodCastleWindow(const Ui::GameUiContext& context)
{
    if (!context.world.Mouse().pendingClick)
        return {};
    std::optional<std::int32_t> chosen;
    float top = F32(Npc::BridgeTop);
    for (std::size_t bridge = 0; bridge < Npc::BridgeCount; ++bridge)
    {
        // 0x5e5f61..0x5e6080: each bridge opens and closes the own record for its level before checking the mouse.
        const Kernel::ActorState& hero = context.world.Hero();
        const LevelRange& levels =
            Npc::BridgeLevels[bridge + (SecondClass(hero.characterClass) ? Npc::BridgeCount : 0)];
        bool open = true;
        {
            const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random,
                                            Models::OwnRecordCloseRandoms);
            const std::int32_t level = context.world.OwnCharacter().level;
            if (level > levels[1] || level < levels[0])
                open = false;
        }
        if (open && InRow(context, static_cast<double>(top), Npc::BridgeHeight))
        {
            chosen = static_cast<std::int32_t>(bridge) + 1;
            break;
        }
        top = F32(static_cast<double>(top) + Npc::BridgeStep);
    }
    if (!chosen)
        return {};
    context.world.Mouse().pendingClick = false;
    if (context.world.Cursor().count != 0)
        return {};
    std::int32_t place = FindInventoryItem(context.world.Inventory(), CloakOfInvisibility, *chosen);
    if (*chosen == LastBridge && place == -1)
        place = FindInventoryItem(context.world.Inventory(), CloakOfInvisibility, LastBridgeSecondCloak);
    if (place == -1)
        return MessageBoxOf(context, NoCloakText, "0x5e613d");
    return Chat::SendRaw(context.chat,
                         Protocol::Events::WriteBloodCastleEntry(static_cast<std::uint8_t>(*chosen),
                                                                 static_cast<std::uint8_t>(place + BridgePlaceBias)),
                         "0x5e62cb");
}
} // namespace

std::int32_t CountInventoryItems(const Kernel::OwnInventory& inventory, Tables::ItemCode type, std::int32_t level)
{
    constexpr std::int32_t AnyLevel = -1;
    std::int32_t count = 0;
    for (const Kernel::ItemState& item : inventory.cells)
    {
        if (Tables::SignedItemCode(item.id) != type)
            continue;
        if (type != Tables::SignedNoItem && static_cast<std::int32_t>(item.occupied) <= 0)
            continue;
        if (level == AnyLevel || LevelOf(item) == level)
            ++count;
    }
    return count;
}

std::int32_t FindInventoryItem(const Kernel::OwnInventory& inventory, Tables::ItemCode type, std::int32_t level)
{
    constexpr std::int32_t Side = 8;
    for (std::int32_t column = Side - 1; column >= 0; --column)
    {
        for (std::int32_t row = Side - 1; row >= 0; --row)
        {
            const std::int32_t index = row * Side + column;
            const Kernel::ItemState& item = inventory.cells[static_cast<std::size_t>(index)];
            if (Tables::ItemCode{item.id} != type || static_cast<std::int32_t>(item.occupied) <= 0)
                continue;
            if (level == -1 || LevelOf(item) == level)
                return index;
        }
    }
    return -1;
}

Result DrawTheEventNpcWindow(Ui::GameHudContext& context, EventsState& events, Ui::PanelRegistry& panels)
{
    EventNpcView view;
    if (panels.IsOpen(Ui::EventNpcPanel))
    {
        if (auto filled = FillTheDevilSquare(context, events, view); !filled.HasValue())
            return filled;
        if (events.windowPorts != nullptr)
            events.windowPorts->show(EventWindowLayer::DevilSquare, {.npc = &view});
        else
            DrawTheDevilSquare(context, view);
        return {};
    }
    if (!panels.IsOpen(Ui::SecondEventNpcPanel))
        return {};
    if (auto filled = FillTheBloodCastle(context, view); !filled.HasValue())
        return filled;
    if (events.windowPorts != nullptr)
        events.windowPorts->show(EventWindowLayer::BloodCastle, {.npc = &view});
    else
        DrawTheBloodCastle(context, view);
    return {};
}

Result StepTheEventNpcWindow(const Ui::GameUiContext& context, const EventsState& events, Ui::PanelRegistry& panels)
{
    if (panels.IsOpen(Ui::EventNpcPanel))
    {
        context.world.GameUi().npcWindowX = Npc::WindowLeft;
        context.world.GameUi().npcWindowY = Npc::WindowTop;
        return StepTheDevilSquareWindow(context, events, panels);
    }
    if (!panels.IsOpen(Ui::SecondEventNpcPanel))
        return {};
    context.world.GameUi().npcWindowX = Npc::WindowLeft;
    context.world.GameUi().npcWindowY = Npc::WindowTop;
    return StepTheBloodCastleWindow(context);
}
EventNpcPanels::EventNpcPanels(EventsState& events, const Tables::TablesState& tables,
                               std::function<void(Protocol::Outgoing)> send)
    : m_events(events), m_tables(tables), m_send(std::move(send))
{
}

Core::Expected<bool, std::string> EventNpcPanels::Closing(Ui::PanelId id, bool /*aux*/)
{
    if (!m_send)
        return Core::Unexpected(
            std::format("0x657ab0({:#x}): cerrar el NPC de evento manda el C1 03 31 sin el cable", id));
    m_send(Protocol::Session::WriteWindowClose());
    return true;
}

Core::Expected<void, std::string> EventNpcPanels::Draw(Ui::PanelId /*window*/, Ui::GameHudContext& context,
                                                       Ui::PanelRegistry& panels)
{
    // 0x5f75cb: 0x5f58f0, the event NPCs (CL9 milestone 11), which starts with their IsOpen.
    if (auto drawn = DrawTheEventNpcWindow(context, m_events, panels); !drawn.HasValue())
        return drawn;
    // 0x5f75d0: 0x5f6550, with 0x78abb00 other than 0.
    if (context.world.Panels().field78abb00 == 0)
        return {};
    return DrawTheEventChipWindow(context, m_events, m_tables);
}

} // namespace Client::Events
