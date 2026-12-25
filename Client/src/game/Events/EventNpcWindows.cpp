#include "Events/EventNpcWindows.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "Events/EventChipWindow.h"
#include "Events/EventWindowFill.h"
#include "Events/EventWindowPlaces.h"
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
#include "Ui/WindowZones.h"
#include "Ui/Widget.h"
#include "Kernel/WindowLayouts.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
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

bool InRow(const Ui::GameUiContext& context, const Ui::Rect& row)
{
    return row.x <= context.mouseX && context.mouseX < row.x + row.width && row.y <= context.mouseY &&
           context.mouseY < row.y + row.height;
}

void WriteTheCorner(const Ui::GameUiContext& context, const Kernel::LayoutBox& window)
{
    context.world.GameUi().npcWindowX = window.left;
    context.world.GameUi().npcWindowY = window.top;
}

// The document shows the view at its point of the frame; from then on its zones answer and its window gives the corner.
// The batch is left as the ported window left it: white and opaque.
void ShowTheNpcWindow(Ui::GameHudContext& context, const EventsState& events, EventWindowLayer layer,
                      const EventNpcView& view, Kernel::LayoutBox& window)
{
    if (ShowTheViews(events.windowPorts, layer, {.npc = &view}))
    {
        const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(layer)];
        zones.Drawn();
        const Ui::Rect box =
            Ui::ZoneOr(zones, "ventana", -1,
                       Ui::Rect{.x = window.left, .y = window.top, .width = window.width, .height = window.height});
        window = {.left = box.x, .top = box.y, .width = box.width, .height = box.height};
        context.world.GameUi().npcWindowX = window.left;
        context.world.GameUi().npcWindowY = window.top;
    }
    context.sprites.SetColor(Render::Color{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f});
    context.sprites.SetBlend(Render::BlendMode::Opaque);
}

// 0x5e5978..0x5e5f2c.
Result StepTheDevilSquareWindow(const Ui::GameUiContext& context, const EventsState& events, Ui::PanelRegistry& panels)
{
    if (!context.world.Mouse().pendingClick)
        return {};
    std::optional<std::size_t> chosen;
    // 0x5e598c and 0x5e6082: the original's x goes from 285 to 425 without the corner.
    const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(EventWindowLayer::DevilSquare)];
    for (std::size_t square = 0; square < Npc::SquareCount && !chosen; ++square)
    {
        if (InRow(context, EventRowBox(zones, EventWindowLayer::DevilSquare, square)))
            chosen = square;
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
Result StepTheBloodCastleWindow(const Ui::GameUiContext& context, const EventsState& events)
{
    if (!context.world.Mouse().pendingClick)
        return {};
    std::optional<std::int32_t> chosen;
    const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(EventWindowLayer::BloodCastle)];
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
        if (open && InRow(context, EventRowBox(zones, EventWindowLayer::BloodCastle, bridge)))
        {
            chosen = static_cast<std::int32_t>(bridge) + 1;
            break;
        }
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
    Kernel::NpcWindowLayouts& layouts = context.world.GameUi().npcLayouts;
    if (panels.IsOpen(Ui::EventNpcPanel))
    {
        if (auto filled = FillTheDevilSquare(context, events, view); !filled.HasValue())
            return filled;
        ShowTheNpcWindow(context, events, EventWindowLayer::DevilSquare, view, layouts.devilSquare.window);
        return {};
    }
    if (!panels.IsOpen(Ui::SecondEventNpcPanel))
        return {};
    if (auto filled = FillTheBloodCastle(context, events, view); !filled.HasValue())
        return filled;
    ShowTheNpcWindow(context, events, EventWindowLayer::BloodCastle, view, layouts.bloodCastle.window);
    return {};
}

Result StepTheEventNpcWindow(const Ui::GameUiContext& context, const EventsState& events, Ui::PanelRegistry& panels)
{
    const Kernel::NpcWindowLayouts& layouts = context.world.GameUi().npcLayouts;
    if (panels.IsOpen(Ui::EventNpcPanel))
    {
        WriteTheCorner(context, layouts.devilSquare.window);
        return StepTheDevilSquareWindow(context, events, panels);
    }
    if (!panels.IsOpen(Ui::SecondEventNpcPanel))
        return {};
    WriteTheCorner(context, layouts.bloodCastle.window);
    return StepTheBloodCastleWindow(context, events);
}

EventNpcPanels::EventNpcPanels(EventsState& events, const Tables::TablesState& tables,
                               std::function<void(Protocol::Outgoing)> send)
    : m_events(events), m_tables(tables), m_send(std::move(send))
{
}

Core::Expected<bool, std::string> EventNpcPanels::Closing(Ui::PanelId id, bool /*aux*/)
{
    // Opened again, the window keeps the original's rectangles until its first draw.
    const EventWindowLayer layer =
        id == Ui::EventNpcPanel ? EventWindowLayer::DevilSquare : EventWindowLayer::BloodCastle;
    m_events.windowZones[static_cast<std::size_t>(layer)].Opened();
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
