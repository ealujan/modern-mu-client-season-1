#include "Hud/GameUi.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Hud/GameCharacterHud.h"
#include "Hud/GameCommandsWindow.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GamePersonalShopWindow.h"
#include "Hud/GameTradeWindow.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
#include "Player/ItemSetState.h"
#include "Player/OwnDerivedStats.h"
#include "Player/OwnStatHelpers.h"
#include "Tables/ItemTable.h"
#include "Ui/GameUiContext.h"
#include "Ui/PanelRegistry.h"

#include <algorithm>
#include <cstdint>
#include <string>

namespace Client::Hud
{
namespace
{
// 0x65c966..0x65ca6d: [0x6eed3c] from +0x9304 to +0x9347 at 0 (the four bytes and the two names), and with the own
// record open around it (3848 rand() when closing it without other accesses), 0x550d10 if 0x550cf0 finds an equipment
// slot with durability (+0x1a) at 0, which happens with any empty slot.
Core::Expected<void, std::string> OpenTheCharacter(Kernel::WorldState& world, Crt::CrtRandom& random,
                                                   const Tables::ItemTable* items,
                                                   const Tables::ItemSetTables* itemSetTables)
{
    Player::ItemSetState& sets = world.ItemSets();
    sets.names = {};
    sets.byte9304 = 0;
    sets.byte9305 = 0;
    sets.byte9306 = 0;
    sets.byte9307 = 0;
    Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    const Models::LogicalAccess access(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    if (std::ranges::none_of(own.equipment, [](const Kernel::ItemState& item) { return item.durability == 0; }))
        return {};
    return Player::RecalculateOwnStats(own, Player::OwnStatsContext{.itemSetTables = itemSetTables,
                                                                    .itemSets = &sets,
                                                                    .items = items,
                                                                    .publishedHero = world.Hero(),
                                                                    .ownRecordAccesses = world.OwnRecordDepth(),
                                                                    .random = random,
                                                                    .held = Player::HeldItemOf(world.Cursor()),
                                                                    .scan505820 = world.FullSetScan()});
}
} // namespace

HudPanels::HudPanels(Kernel::WorldState& world, const ModuleStates& states, Crt::CrtRandom& random,
                     const Tables::ItemTable* items, const Tables::ItemSetTables* itemSetTables)
    : m_world(world), m_states(states), m_random(random), m_items(items), m_itemSetTables(itemSetTables)
{
}

Core::Expected<void, std::string> HudPanels::Opened(Ui::PanelId id, std::uint32_t /*auxiliary*/,
                                                    const Ui::GameUiContext* frame)
{
    if (id == Ui::CharacterPanel)
        return OpenTheCharacter(m_world, m_random, m_items, m_itemSetTables);
    // 0x659f3d: 0x491080(0x186, 0x106) reads the UI step's view and the old windows' globals.
    if (frame == nullptr)
        return Core::Unexpected(std::string("0x659f3d: abrir los amigos fuera del paso de la UI"));
    return OpenTheFriendsWindow(*frame, m_states.chat);
}

Core::Expected<void, std::string> HudPanels::Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                  Ui::PanelRegistry& panels)
{
    switch (window)
    {
    case Ui::CharacterPanel:
        // 0x5f7487: 0x5ee2e0 and the close button, with the character window open.
        if (!panels.IsOpen(Ui::CharacterPanel))
            return {};
        return DrawTheCharacterWindow(context, m_states.character);
    case Ui::InventoryPanel:
        // 0x5f2340, which starts with its IsOpen.
        return DrawTheInventory(context, panels, m_states.inventory);
    case Ui::TradePanel:
        // 0x5f3b40, which starts with its IsOpen.
        return DrawTheTradeWindow(context, m_states.guild, panels, m_states.trade);
    case Ui::PersonalShopPanel:
        // 0x5f3030, which starts with its IsOpen (CL9 milestone 7).
        return DrawThePersonalShopWindow(context, panels, m_states.personalShop);
    case Ui::CommandsPanel:
        // 0x5f75fa: 0x40a650, which starts with +4 of [0x6e592c].
        return DrawTheCommandsWindow(context, m_states.commands);
    default:
        return IPanel::Draw(window, context, panels);
    }
}
} // namespace Client::Hud
