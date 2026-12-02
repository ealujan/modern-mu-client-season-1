#include "Ui/PanelRegistry.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Models/LogicalAccess.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelDialog.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <string>
#include <utility>

namespace Client::Ui
{
namespace
{
// 0x657ab0: the fixed order of the checks (0x657af0..0x659236).
constexpr std::array<PanelId, 26> CloseOrder{CharacterPanel,       PartyPanel,
                                             QuestPanel,           GuildPanel,
                                             SecondGuildPanel,     CastleSiegePanel,
                                             CastleSiegeListPanel, SecondCastleSiegePanel,
                                             SiegeWeaponPanel,     SecondSiegeWeaponPanel,
                                             SiegeGatePanel,       TradePanel,
                                             FriendsPanel,         MovePanel,
                                             WarehousePanel,       ChaosBoxPanel,
                                             CommandsPanel,        PetPanel,
                                             PersonalShopPanel,    OtherShopPanel,
                                             EventNpcPanel,        Panel2000,
                                             SecondEventNpcPanel,  TrainerPanel,
                                             NpcShopPanel,         InventoryPanel};

// 0x65cae0 with 0x4000000: what it closes before the inventory (0x65cbd5).
constexpr PanelId ClosedWithTheInventory = 0x11d9e0;
// 0x65cae0 with 0x2000000 (0x65cba4).
constexpr PanelId ClosedWithTheCharacter = PetPanel | PersonalShopPanel;

// 0x6599a0: what a panel leaves open besides itself and the friends (0x659a3f), by case.
struct KeptOpen
{
    PanelId id;
    PanelId kept;
};
constexpr std::array<KeptOpen, 5> KeptByOpening{{
    {InventoryPanel, CharacterPanel},    // 0x65bfe0
    {QuestPanel, CharacterPanel},        // 0x659c50
    {PetPanel, CharacterPanel},          // 0x659fd9
    {CharacterPanel, InventoryPanel},    // 0x65c94b
    {PersonalShopPanel, InventoryPanel}, // 0x65ac3f; 0x20000 closes it with the rest
}};

// 0x659860: with one of these open nothing opens, checked in this order (two of them draw a rand()).
constexpr std::array<PanelId, 8> BlockingPanels{NpcShopPanel,     TradePanel, WarehousePanel,    ChaosBoxPanel,
                                                SecondGuildPanel, Panel2000,  PersonalShopPanel, OtherShopPanel};

// 0x659860: the panel that has to be open for another one to open.
constexpr std::array<KeptOpen, 2> OpensOnlyBeside{{{PetPanel, CharacterPanel}, {PersonalShopPanel, InventoryPanel}}};

// 0x5bb8e3..0x5bb9a3: with the inventory, any of these leaves the world at 260, checked in this order.
constexpr std::array<PanelId, 9> SecondPanelsOfTheInventory{CharacterPanel,      NpcShopPanel,      WarehousePanel,
                                                            ChaosBoxPanel,       TradePanel,        EventNpcPanel,
                                                            SecondEventNpcPanel, PersonalShopPanel, OtherShopPanel};

// 0x5bba0f..0x5bba5c: without any of these (and 0x78abb00 at 0), the world is 640 wide; checked in this order.
constexpr std::array<PanelId, 8> RightPanelsBeforeTheChips{
    InventoryPanel, CharacterPanel,   PartyPanel,           SecondGuildPanel,
    GuildPanel,     CastleSiegePanel, CastleSiegeListPanel, SecondCastleSiegePanel};
constexpr std::array<PanelId, 3> RightPanelsAfterTheChips{QuestPanel, Panel2000, CommandsPanel};
// 0x5f7440's windows in the order it draws them, then 0x6579e0's (the panels' dialog goes last): the party at
// 0x5f7474, the character at 0x5f7487, the inventory (0x5f2340), the trade (0x5f3b40), the personal shop (0x5f3030),
// the NPC shop (0x5f4720), the chaos box at 0x5f75b2, the trainer at 0x5f75b7, the siege's controls, the warehouse
// (0x5f4e30), the event NPCs with the chips at 0x5f75cb, the quests at 0x5f75db, the pet at 0x5f75e7, panel 0x2000,
// the commands at 0x5f75fa, the two guilds through their vtables (0x6579e0 and 0x657a18) and the castle's windows.
constexpr std::array<PanelId, 18> WindowsInDrawOrder{
    PartyPanel,    CharacterPanel, InventoryPanel,   TradePanel,       PersonalShopPanel, NpcShopPanel,
    ChaosBoxPanel, TrainerPanel,   SiegeWeaponPanel, WarehousePanel,   EventNpcPanel,     QuestPanel,
    PetPanel,      Panel2000,      CommandsPanel,    SecondGuildPanel, GuildPanel,        CastleSiegePanel};

PanelId KeptBy(PanelId id)
{
    const auto rule = std::ranges::find(KeptByOpening, id, &KeptOpen::id);
    return rule != KeptByOpening.end() ? rule->kept : 0;
}

std::size_t BitOf(PanelId id)
{
    return static_cast<std::size_t>(std::countr_zero(id));
}
// 0x659fa3.. and 0x65c009: the mode of the CS list and of the trainer that go with the inventory.
constexpr std::int32_t InventoryCompanionMode = 3;
// 0x659860: the quest at 1 lets nothing open.
constexpr std::uint8_t BlockingQuestState = 1;
// 0x6598d4..0x6598e4: the friends and the commands do not open in Chaos Castle (18 to 23).
using Maps::FirstChaosCastleMap;
using Maps::LastChaosCastleMap;
// 0x65ca72..0x65ca88 and 0x65cc2c..0x65cc3a: the two sounds of opening and closing.
constexpr Audio::SoundId FirstPanelSound = Sound::ButtonClickSound;
constexpr Audio::SoundId SecondPanelSound = Sound::CreateWindowSound;
// 0x420cc0: the value of 0x723911 with the pet panel open.
constexpr std::uint8_t PetPanelOpen = 2;
// 0x657880
constexpr std::int32_t EscapeKey = 0x1b;
// 0x6689d0: the guild master's status (+0x368).
constexpr std::uint8_t GuildMaster = 0x80;
// 0x661b90: an empty slot's type WORD.
constexpr std::uint16_t EmptySlot = 0xffff;
// 0x659290(0) and 0x657880: the bits they walk, from 1 to 0x40000000.
constexpr PanelId LastScannedBit = 0x40000000;

// A read of a protected byte: opens the entry, reads the value and closes it (0x6594a3..0x6595cf with 0x10000 and
// 0x6597f9..0x659847 with 0x20). If the count ends at 0, it draws a rand().
bool ReadProtected(const std::uint8_t& value, std::uint8_t& depth, Crt::CrtRandom& random)
{
    const Models::LogicalAccess access(depth, random, 1);
    return value != 0;
}

// A write of a protected byte (0x65ba67..0x65bd57 opens the shop, 0x658e28..0x658fd7 closes it): the same access,
// with its rand() on closing it.
void WriteProtected(std::uint8_t& value, std::uint8_t& depth, Crt::CrtRandom& random, std::uint8_t written)
{
    const Models::LogicalAccess access(depth, random, 1);
    value = written;
}

// 0x6236f0(0x8e) on opening the chaos box (0x65aaf2) and its return to 0 on closing it (0x658928..0x658934).
constexpr std::int32_t ChaosBoxDialog = 0x8e;

// The wave of each panel milestone 1 neither opens nor closes (06 § HUD y ventanas, "Los paneles").
const char* WaveOf(PanelId id)
{
    switch (id)
    {
    case FriendsPanel:
        return "la ventana de amigos, sin el paso de las ventanas viejas (CL9 hito 9)";
    case GuildPanel:
    case SecondGuildPanel:
        return "la CL9.4 (hito 8, las ventanas del gremio)";
    case TradePanel:
        return "la CL9.4";
    case WarehousePanel:
    case ChaosBoxPanel:
    case TrainerPanel:
    case NpcShopPanel:
        return "la CL9.3";
    case EventNpcPanel:
    case SecondEventNpcPanel:
    case CastleSiegePanel:
    case CastleSiegeListPanel:
    case SecondCastleSiegePanel:
        return "la CL9.5";
    default:
        return "la CL9";
    }
}

std::string OpenCut(PanelId id)
{
    return std::format("0x6599a0({:#x}): abrir este panel es de {}", id, WaveOf(id));
}

std::string CloseCut(PanelId id)
{
    return std::format("0x657ab0({:#x}): cerrar este panel es de {}", id, WaveOf(id));
}

// What opening a panel whose owner the session did not register stops with.
std::string OpenedWithoutItsOwner(PanelId id)
{
    switch (id)
    {
    case PartyPanel:
        return "0x659aa0: abrir la party pide la lista (C1 03 42) sin el cable";
    case GuildPanel:
        return "0x6599a0(0x10): abrir el gremio pide la lista (C1 03 52) sin el cable";
    case TrainerPanel:
        return "0x65be8b: abrir el entrenador sin el mundo (0x449940)";
    case PersonalShopPanel:
    case OtherShopPanel:
        return std::format("{:#x}: abrir la tienda personal sin sus mapas", id);
    case QuestPanel:
        return "0x419840: abrir las misiones sin [0x710148]";
    case PetPanel:
        return "0x659ff6: abrir la mascota pide el cuervo y el caballo (C1 A9) sin el cable";
    case CharacterPanel:
        return "0x65c966: abrir el personaje sin el mundo ([0x6eed3c] y 0x550d10)";
    case WarehousePanel:
    case ChaosBoxPanel:
        return std::format("0x6599a0({:#x}): abrir la ventana del NPC sin el mundo", id);
    default:
        return OpenCut(id);
    }
}

// What closing a panel whose owner the session did not register stops with.
std::string ClosedWithoutItsOwner(PanelId id)
{
    switch (id)
    {
    case TradePanel:
        return "0x657fb5: cerrar el comercio sin sus grillas (0x78a5a20)";
    case PersonalShopPanel:
    case OtherShopPanel:
        return "0x6589cb: cerrar la tienda personal sin 0x5eb020";
    case QuestPanel:
        return "0x419900: cerrar las misiones manda el C1 03 31 sin el cable";
    case WarehousePanel:
    case ChaosBoxPanel:
    case TrainerPanel:
    case NpcShopPanel:
        return std::format("0x657ab0({:#x}): cerrar la ventana del NPC sin el mundo", id);
    default:
        return CloseCut(id);
    }
}
} // namespace

Core::Expected<void, std::string> IPanel::Opened(PanelId id, std::uint32_t /*auxiliary*/,
                                                 const GameUiContext* /*frame*/)
{
    return Core::Unexpected(OpenCut(id));
}

Core::Expected<bool, std::string> IPanel::Closing(PanelId id, bool /*aux*/)
{
    return Core::Unexpected(CloseCut(id));
}

Core::Expected<void, std::string> IPanel::Refused(PanelId id)
{
    return Core::Unexpected(CloseCut(id));
}

Core::Expected<void, std::string> IPanel::Step(PanelId id, const GameUiContext& /*frame*/)
{
    return Core::Unexpected(std::format("0x657930({:#x}): este panel no tiene paso", id));
}

Core::Expected<void, std::string> IPanel::Draw(PanelId window, GameHudContext& /*context*/, PanelRegistry& /*panels*/)
{
    return Core::Unexpected(std::format("0x5f7440({:#x}): este panel no dibuja esa ventana", window));
}

PanelTable::PanelTable(const PanelTable& /*other*/) noexcept {}

PanelTable& PanelTable::operator=(const PanelTable& /*other*/) noexcept
{
    return *this;
}

PanelTable::PanelTable(PanelTable&& /*other*/) noexcept {}

PanelTable& PanelTable::operator=(PanelTable&& /*other*/) noexcept
{
    return *this;
}

void PanelTable::Register(PanelId ids, IPanel& panel)
{
    for (PanelId rest = ids; rest != 0; rest &= rest - 1)
        m_panels[BitOf(rest)] = &panel;
}

void PanelTable::RegisterTheWindows(PanelId windows, IPanel& panel)
{
    for (PanelId rest = windows; rest != 0; rest &= rest - 1)
        m_windows[BitOf(rest)] = &panel;
}

void PanelTable::Unregister(const IPanel& panel)
{
    std::ranges::replace(m_panels, &panel, nullptr);
    std::ranges::replace(m_windows, &panel, nullptr);
}

void PanelTable::RegisterTheDialog(IPanelDialog* dialog)
{
    m_dialog = dialog;
}

IPanel* PanelTable::PanelOf(PanelId id) const
{
    if (!std::has_single_bit(id))
        return nullptr;
    return m_panels[BitOf(id)];
}

IPanel* PanelTable::WindowOf(PanelId window) const
{
    if (!std::has_single_bit(window))
        return nullptr;
    return m_windows[BitOf(window)];
}

IPanelDialog* PanelTable::Dialog() const
{
    return m_dialog;
}

// 0x661b90.
bool CastleSeniorBusy(const Kernel::WorldState& world)
{
    const Kernel::WorldRuntime& runtime = world.Runtime();
    return runtime.cursorItemCount > 0 ||
           std::ranges::any_of(runtime.npcGrids.chaosBox, [](const auto& item) { return item.id != EmptySlot; });
}

// 0x6689d0.
bool HeroCanCraftAtTheCastle(const Kernel::WorldState& world)
{
    const Kernel::ActorState& hero = world.Hero();
    return static_cast<std::int16_t>(hero.word1f2) >= 0 && hero.guildStatus == GuildMaster;
}

PanelRegistry::PanelRegistry(Kernel::WorldState& world, Crt::CrtRandom& random, const GameUiContext* frame)
    : m_world(world), m_random(random), m_frame(frame), m_state(world.Runtime().panels),
      m_dialogs(world.Runtime().dialogs)
{
}

PanelRegistry::PanelRegistry(const GameUiContext& frame) : PanelRegistry(frame.world, frame.random, &frame) {}

IPanel* PanelRegistry::PanelOf(PanelId id) const
{
    return m_world.Runtime().panelTable.PanelOf(id);
}

PanelDialogAnswer PanelRegistry::DialogAnswer() const
{
    IPanelDialog* dialog = m_world.Runtime().panelTable.Dialog();
    if (dialog == nullptr)
        return {};
    return [dialog](PanelDialogOwner owner, std::uint32_t reason) { return dialog->Answer(owner, reason); };
}

Core::Expected<void, std::string> PanelRegistry::OpenedByItsOwner(PanelId id, std::uint32_t auxiliary)
{
    IPanel* panel = PanelOf(id);
    if (panel == nullptr)
        return Core::Unexpected(OpenedWithoutItsOwner(id));
    return panel->Opened(id, auxiliary, m_frame);
}

Core::Expected<bool, std::string> PanelRegistry::ClosedByItsOwner(PanelId id, bool aux)
{
    IPanel* panel = PanelOf(id);
    if (panel == nullptr)
        return Core::Unexpected(ClosedWithoutItsOwner(id));
    return panel->Closing(id, aux);
}

bool PanelRegistry::IsOpen(PanelId id)
{
    if (id == AnyPanel)
    {
        for (PanelId bit = 1; bit <= LastScannedBit; bit <<= 1)
        {
            if (IsOpen(bit))
                return true;
        }
        return false;
    }
    const DelegatedPanels& delegated = m_state.delegated;
    switch (id)
    {
    case FriendsPanel:
    {
        // 0x490a00(old+0x48): the friends window in the old manager.
        Ui::OldWindowManager& oldWindows = m_world.Runtime().oldWindows;
        return FindTheOldWindow(oldWindows, oldWindows.friends) != nullptr;
    }
    case MovePanel:
        return m_state.overlayMode == MoveOverlayMode;
    case PartyPanel:
        return m_state.party != 0;
    case QuestPanel:
        return delegated.quest != 0;
    case GuildPanel:
        return delegated.guild != 0;
    case TradePanel:
        return ReadProtected(m_state.trade, m_state.tradeDepth, m_random);
    case WarehousePanel:
        return m_state.warehouse != 0;
    case ChaosBoxPanel:
        return m_state.chaosBox != 0;
    case CommandsPanel:
        return delegated.commands != 0;
    case PetPanel:
        // 0x420cc0: only 2 (0x420cc0 compares with 2).
        return delegated.pet == PetPanelOpen;
    case PersonalShopPanel:
    case OtherShopPanel:
        return m_state.personalShop != 0;
    case EventNpcPanel:
        return m_state.eventNpcKind == 0 && m_state.eventNpc != 0;
    case Panel2000:
        return m_state.panel2000 != 0;
    case SecondEventNpcPanel:
        return m_state.eventNpcKind == 1 && m_state.eventNpc != 0;
    case TrainerPanel:
        return delegated.trainer > 0;
    case NpcShopPanel:
        return ReadProtected(m_state.npcShop, m_state.npcShopDepth, m_random);
    case SecondGuildPanel:
        return delegated.secondGuild != 0;
    case CastleSiegePanel:
        return delegated.castleSiege != 0;
    case CastleSiegeListPanel:
        return delegated.castleSiegeList != 0;
    case SecondCastleSiegePanel:
        return delegated.secondCastleSiege != 0;
    case SiegeWeaponPanel:
        return delegated.siegeWeapon == 1;
    case SecondSiegeWeaponPanel:
        return delegated.siegeWeapon == 2;
    case SiegeGatePanel:
        return delegated.siegeGate != 0;
    case CharacterPanel:
        return m_state.character != 0;
    case InventoryPanel:
        return m_state.inventory != 0;
    default:
        return false;
    }
}

bool PanelRegistry::CanOpen(PanelId id)
{
    if (std::ranges::any_of(BlockingPanels, [this](PanelId open) { return IsOpen(open); }))
        return false;
    const std::int32_t dialog = m_dialogs.current;
    if (dialog != PanelFriendlyDialog && dialog != 0)
        return false;
    if (m_state.field78abb00 != 0 || m_state.delegated.quest == BlockingQuestState)
        return false;
    const bool busy = CastleSeniorBusy(m_world);
    if (IsOpen(CastleSiegeListPanel) && busy)
        return false;
    if (const auto beside = std::ranges::find(OpensOnlyBeside, id, &KeptOpen::id); beside != OpensOnlyBeside.end())
        return IsOpen(beside->kept);
    const std::int32_t map = m_world.Runtime().map;
    return (id != FriendsPanel && id != CommandsPanel) || map < FirstChaosCastleMap || map > LastChaosCastleMap;
}

Core::Expected<bool, std::string> PanelRegistry::Open(PanelId id, std::uint32_t auxiliary)
{
    if (IsOpen(id) || !CanOpen(id) || m_world.Runtime().ui.logoutRequested)
        return false;
    if (m_dialogs.current != PanelFriendlyDialog)
        PushDialog(m_dialogs, 0);
    // 0x659a3f: all but the id and the friends.
    PanelId mask = ~id ^ FriendsPanel ^ KeptBy(id);
    switch (id)
    {
    case MovePanel:
        // 0x659f57: without closing anything.
        m_state.overlayMode = MoveOverlayMode;
        break;
    case InventoryPanel:
    {
        // 0x65bfe0..0x65c01d.
        if (m_state.delegated.trainer == InventoryCompanionMode)
            mask ^= TrainerPanel;
        if (m_state.delegated.castleSiegeListMode == InventoryCompanionMode)
            mask ^= CastleSiegeListPanel;
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            // 0x65c020..0x65c033: 0x7d53708 to 1 and, with a Dark Lord, the raven and horse requests.
            m_state.inventory = 1;
            // 0x65c039..0x65c946: the pet's requests repeated (CL9.2, 08 P-C195), which the pet's owner sends.
            if (Kernel::BaseClassOf(m_world.Hero().characterClass) == Kernel::CharacterClass::DarkLord)
            {
                IPanel* pet = PanelOf(PetPanel);
                if (pet == nullptr)
                    return Core::Unexpected(
                        std::string("0x65c039: abrir el inventario de un Dark Lord pide el cuervo y "
                                    "el caballo (C1 A9) sin el cable"));
                if (auto requested = pet->Opened(InventoryPanel, auxiliary, m_frame); !requested.HasValue())
                    return Core::Unexpected(std::move(requested).Error());
            }
        }
        break;
    }
    case PartyPanel:
    {
        // 0x659a82..0x659c44: with what it closed, the count to 0, the list request and the party.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
                return Core::Unexpected(std::move(opened).Error());
            m_state.party = 1;
        }
        break;
    }
    case CommandsPanel:
    {
        // 0x65a91c..0x65a934: with what it closed, [0x6e592c]'s +4.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
            m_state.delegated.commands = 1;
        break;
    }
    case WarehousePanel:
    case ChaosBoxPanel:
    case NpcShopPanel:
    {
        if (auto opened = OpenTheNpcWindow(id, mask); !opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        break;
    }
    case GuildPanel:
    {
        // 0x659c7a..0x659e41: with what it closed, the C1 03 52 and 0x6522d0.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
                return Core::Unexpected(std::move(opened).Error());
            m_state.delegated.guild = 1;
        }
        break;
    }
    case SecondGuildPanel:
    {
        // 0x65be98..0x65beb5: with what it closed, 0x657090.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
            m_state.delegated.secondGuild = 1;
        break;
    }
    case FriendsPanel:
        // 0x659f3d: without closing anything, 0x491080(0x186, 0x106) and the sounds.
        if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        break;
    case TradePanel:
    {
        // 0x659e46..0x659f38: with what it closed, the inventory (0x6599a0(0x4000000, 0), with its sounds) and the
        // protected byte 0x7d53711 to 1: opening the entry, writing and closing it (a rand() if it is left with no
        // accesses).
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            auto inventory = Open(InventoryPanel);
            if (!inventory.HasValue())
                return inventory;
            const Models::LogicalAccess access(m_state.tradeDepth, m_random, 1);
            m_state.trade = 1;
        }
        break;
    }
    case PersonalShopPanel:
    case OtherShopPanel:
    {
        // 0x65ac3f..0x65b227 (0x800, which leaves the inventory open) and 0x65b319..0x65ba41 (0x20000, which closes it
        // with the rest): with what it closed, the inventory (0x6599a0(0x4000000, 0)), the shop's part and 0x7d5370f
        // to 1.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            auto inventory = Open(InventoryPanel);
            if (!inventory.HasValue())
                return inventory;
            if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
                return Core::Unexpected(std::move(opened).Error());
            m_state.personalShop = 1;
        }
        break;
    }
    case QuestPanel:
    case TrainerPanel:
    case CastleSiegePanel:
    case CastleSiegeListPanel:
    case SecondCastleSiegePanel:
    case SiegeWeaponPanel:
    case SecondSiegeWeaponPanel:
    case SiegeGatePanel:
    {
        // 0x659c50..0x659c70 (0x419840(−1)), 0x65be77..0x65be93 (0x449940(1), without opening the inventory),
        // 0x65bef0 (0x64ae10 with aux at 0), the castle's windows (0x661310 and 0x6487c0) and the siege's controls
        // (0x44dcf0 and 0x44f770, aux the gate's key): with what it closed, the owner's opening.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
                return Core::Unexpected(std::move(opened).Error());
        }
        break;
    }
    case Panel2000:
    {
        // 0x65b240..0x65b259: the mask closes before this window's two bytes are set.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            m_state.panel2000 = 1;
            m_state.field78abb08 = 0;
        }
        break;
    }
    case EventNpcPanel:
    case SecondEventNpcPanel:
    {
        // 0x65b265/0x65b29b: the inventory opens before the byte 0x7d53712 and the type 0x7d53714.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            if (auto inventory = Open(InventoryPanel); !inventory.HasValue())
                return inventory;
            m_state.eventNpc = 1;
            m_state.eventNpcKind = id == EventNpcPanel ? 0 : 1;
        }
        break;
    }
    case PetPanel:
    {
        // 0x659fd9..0x65a8af: all but the character and the friends; with what it closed, 0x420cb0 (0x723911 to 2) and
        // the raven and horse requests.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            m_state.delegated.pet = PetPanelOpen;
            if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
                return Core::Unexpected(std::move(opened).Error());
        }
        break;
    }
    case CharacterPanel:
    {
        // 0x65c94b..0x65ca72: all but the inventory and the friends; with what it closed, the character.
        auto closed = CloseByMask(mask);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
            m_state.character = 1;
        if (auto opened = OpenedByItsOwner(id, auxiliary); !opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        break;
    }
    default:
        // 0x65bfcb: an id without a case exits with 0 and without sounds.
        return false;
    }
    PlayTheSounds();
    return true;
}

Core::Expected<bool, std::string> PanelRegistry::Close(PanelId id)
{
    return Close(id, false);
}

Core::Expected<bool, std::string> PanelRegistry::Close(PanelId id, bool aux)
{
    if (!IsOpen(id))
        return false;
    switch (id)
    {
    case NpcShopPanel:
    case CastleSiegePanel:
    case TrainerPanel:
    case ClosedPanel:
    case TradePanel:
    case WarehousePanel:
    case ChaosBoxPanel:
    case EventNpcPanel:
    {
        // 0x65cb5b: the panel and, if it closed, the inventory, both with `aux`.
        auto closed = CloseByMask(id, aux);
        if (!closed.HasValue())
            return closed;
        if (closed.Value())
        {
            auto inventory = CloseByMask(InventoryPanel, aux);
            if (!inventory.HasValue())
                return inventory;
        }
        break;
    }
    case CastleSiegeListPanel:
    {
        // 0x65cb7a..0x65cb9d: 0x661b90 (cursor or box), notice 1641 and the wrapper's sounds even if it does not close.
        if (CastleSeniorBusy(m_world))
        {
            IPanel* castle = PanelOf(id);
            if (castle == nullptr)
                return Core::Unexpected(CloseCut(id));
            if (auto warning = castle->Refused(id); !warning.HasValue())
                return Core::Unexpected(std::move(warning).Error());
            break;
        }
        auto closed = CloseByMask(id, aux);
        if (!closed.HasValue())
            return closed;
        if (closed.Value() && m_state.delegated.castleSiegeListMode == InventoryCompanionMode)
        {
            auto inventory = CloseByMask(InventoryPanel, aux);
            if (!inventory.HasValue())
                return inventory;
        }
        break;
    }
    case CharacterPanel:
    {
        auto companions = CloseByMask(ClosedWithTheCharacter);
        if (!companions.HasValue())
            return companions;
        if (companions.Value())
        {
            auto character = CloseByMask(CharacterPanel);
            if (!character.HasValue())
                return character;
        }
        break;
    }
    case InventoryPanel:
    {
        // 0x65cbbb: with an item on the cursor or in the chaos box, only the sounds.
        if (CastleSeniorBusy(m_world))
            break;
        auto companions = CloseByMask(ClosedWithTheInventory);
        if (!companions.HasValue())
            return companions;
        if (companions.Value())
        {
            auto inventory = CloseByMask(InventoryPanel);
            if (!inventory.HasValue())
                return inventory;
        }
        break;
    }
    default:
    {
        auto closed = CloseByMask(id);
        if (!closed.HasValue())
            return closed;
        break;
    }
    }
    PlayTheSounds();
    return true;
}

Core::Expected<bool, std::string> PanelRegistry::CloseByMask(PanelId mask)
{
    return CloseByMask(mask, false);
}

Core::Expected<bool, std::string> PanelRegistry::CloseByMask(PanelId mask, bool aux)
{
    // [EBP−0xd] starts at 1 and only the warehouse and the chaos box that do not close (0x658534, 0x658961) and the
    // trainer with something in its box (0x658df7) clear it; the panels after them close anyway.
    bool closedAll = true;
    for (const PanelId id : CloseOrder)
    {
        if ((mask & id) == 0 || !IsOpen(id))
            continue;
        switch (id)
        {
        case WarehousePanel:
        case ChaosBoxPanel:
        case TrainerPanel:
        case NpcShopPanel:
        {
            auto closed = CloseTheNpcWindow(id);
            if (!closed.HasValue())
                return closed;
            closedAll = closedAll && closed.Value();
            break;
        }
        case CharacterPanel:
            m_state.character = 0;
            break;
        case PartyPanel:
            m_state.party = 0;
            break;
        case MovePanel:
            m_state.overlayMode = 0;
            break;
        case TradePanel:
        {
            // 0x657fb5..0x6584cb: the 3D and the grids, and the protected byte to 0 (a rand() on closing the entry).
            if (auto closed = ClosedByItsOwner(id, aux); !closed.HasValue())
                return closed;
            const Models::LogicalAccess access(m_state.tradeDepth, m_random, 1);
            m_state.trade = 0;
            break;
        }
        case CommandsPanel:
            ResetTheCommands(m_state.delegated);
            break;
        case GuildPanel:
        case SecondGuildPanel:
        case SiegeWeaponPanel:
        case SecondSiegeWeaponPanel:
        case SiegeGatePanel:
        case CastleSiegePanel:
        case CastleSiegeListPanel:
        case SecondCastleSiegePanel:
        {
            // 0x657b50 and 0x657b73: vtable + 0x2c of [0x7d536f0] (0x6522f0) and of [0x7d536f4] (0x6570b0), without
            // checking anything; the siege's controls, the registration (0x64b200) and the castle's windows. Those of
            // 0x657bb7/0x657bda are void calls: a busy Senior does not clear the registry's return flag.
            if (auto closed = ClosedByItsOwner(id, aux); !closed.HasValue())
                return closed;
            break;
        }
        case PersonalShopPanel:
        case OtherShopPanel:
        {
            // 0x6589b6..0x6589f4: 0x5eb020 and 0x7d5370f to 0. Both share the byte: the second one is no longer open.
            if (auto closed = ClosedByItsOwner(id, aux); !closed.HasValue())
                return closed;
            m_state.personalShop = 0;
            break;
        }
        case PetPanel:
            // 0x6589b1: 0x420ca0, 0x723911 to 0.
            m_state.delegated.pet = 0;
            break;
        case QuestPanel:
        {
            // 0x657b2b: 0x419900, the window to 0 and the C1 03 31.
            IPanel* quests = PanelOf(id);
            if (quests == nullptr)
                return Core::Unexpected(ClosedWithoutItsOwner(id));
            m_state.delegated.quest = 0;
            if (auto closed = quests->Closing(id, aux); !closed.HasValue())
                return closed;
            break;
        }
        case FriendsPanel:
        {
            // 0x6584e5: 0x4914e0.
            Kernel::WorldRuntime& runtime = m_world.Runtime();
            if (auto closed = DropTheFriendsWindow(runtime.oldWindows, runtime.ui.pressedButton); !closed.HasValue())
                return Core::Unexpected(std::move(closed).Error());
            break;
        }
        case InventoryPanel:
            // 0x659250..0x65926a.
            m_state.inventory = 0;
            m_state.field78abb09 = 0;
            m_state.repairMode = 0;
            m_state.field78abb00 = 0;
            m_state.field78abb04 = 0;
            break;
        case Panel2000:
            // 0x658be3..0x658bea: nothing sent; 0x5e74f0's buttons send the C1 03 31 before CloseAll.
            m_state.panel2000 = 0;
            m_state.field78abb08 = 0;
            break;
        case EventNpcPanel:
        case SecondEventNpcPanel:
            // 0x658a18..0x658bc7 and 0x658c0e..0x658dbe: the C1 03 31 in the clear before 0x7d53712 to 0.
            if (auto closed = ClosedByItsOwner(id, aux); !closed.HasValue())
                return closed;
            m_state.eventNpc = 0;
            break;
        default:
            return Core::Unexpected(CloseCut(id));
        }
    }
    return closedAll;
}

Core::Expected<void, std::string> PanelRegistry::OpenTheNpcWindow(PanelId id, PanelId mask)
{
    // 0x659f66, 0x65a93d and 0x65ba46: with the rest closed, it goes on; otherwise, only the sounds.
    auto closed = CloseByMask(mask);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    if (!closed.Value())
        return {};
    // The wiring goes before opening the inventory because the C1 04 BD 09 goes first (0x65a956..0x65ac07). The
    // original writes 0x6c932f, 0x78abb20 (0x659f8d..0x659f94) and 0x7d2dc80 (0x65ac28) after, but 0x6599a0(0x4000000)
    // does not read them.
    if (id != NpcShopPanel)
    {
        if (auto opened = OpenedByItsOwner(id, 0); !opened.HasValue())
            return opened;
    }
    // 0x659f81, 0x65aac1.. and 0x65ba62: without checking whether it opened.
    if (auto inventory = Open(InventoryPanel); !inventory.HasValue())
        return Core::Unexpected(std::move(inventory).Error());
    switch (id)
    {
    case WarehousePanel:
        m_state.warehouse = 1;
        break;
    case ChaosBoxPanel:
        m_state.chaosBox = 1;
        PushDialog(m_dialogs, ChaosBoxDialog);
        break;
    default:
        WriteProtected(m_state.npcShop, m_state.npcShopDepth, m_random, 1);
        m_state.repairCursor = 0;
        break;
    }
    return {};
}

Core::Expected<bool, std::string> PanelRegistry::CloseTheNpcWindow(PanelId id)
{
    // 0x658e0e..0x658fd7: the shop sets its byte to 0 before sending the C1 03 31 and emptying the grid.
    if (id == NpcShopPanel)
        WriteProtected(m_state.npcShop, m_state.npcShopDepth, m_random, 0);
    auto closing = ClosedByItsOwner(id, false);
    if (!closing.HasValue() || !closing.Value())
        return closing;
    if (id == WarehousePanel)
        m_state.warehouse = 0;
    if (id == ChaosBoxPanel)
    {
        if (m_dialogs.current == ChaosBoxDialog)
            m_dialogs.current = 0;
        m_state.chaosBox = 0;
    }
    return true;
}

Core::Expected<bool, std::string> PanelRegistry::PanelKey(std::int32_t virtualKey)
{
    // 0x657880: 0x660410 first, which returns 0 when closed.
    auto dialog = ThePanelDialogKey(m_state.delegated.panelDialog, virtualKey, DialogAnswer());
    if (!dialog.HasValue() || dialog.Value())
        return dialog;
    if (virtualKey != EscapeKey)
        return false;
    for (PanelId bit = 1; bit <= LastScannedBit; bit <<= 1)
    {
        if (!IsOpen(bit))
            continue;
        auto closed = Close(bit);
        if (!closed.HasValue())
            return closed;
        return true;
    }
    return false;
}

Core::Expected<void, std::string> PanelRegistry::CloseAll()
{
    auto closed = CloseByMask(AllPanels);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return CancelThePanelDialog(m_state.delegated.panelDialog, DialogAnswer());
}

Core::Expected<void, std::string> PanelRegistry::StepTheObjectPanels()
{
    if (PanelDialogHandle(m_state.delegated.panelDialog) != 0)
    {
        IPanelDialog* dialog = m_world.Runtime().panelTable.Dialog();
        if (dialog == nullptr || m_frame == nullptr)
            return Core::Unexpected(
                std::string("0x6605b0: el paso del diálogo de los paneles sin el mouse ni el reloj"));
        if (auto stepped = dialog->StepTheDialog(*m_frame); !stepped.HasValue())
            return stepped;
    }
    // 0x657959 and 0x657977: the two guild windows; then the registration, Senior and the hunting zone.
    for (const PanelId id :
         {SecondGuildPanel, GuildPanel, CastleSiegePanel, CastleSiegeListPanel, SecondCastleSiegePanel})
    {
        if (!IsOpen(id))
            continue;
        IPanel* panel = PanelOf(id);
        if (panel == nullptr || m_frame == nullptr)
            return Core::Unexpected(std::format("0x657930({:#x}): el paso de este panel sin el mouse ni el reloj", id));
        if (auto stepped = panel->Step(id, *m_frame); !stepped.HasValue())
            return stepped;
    }
    return {};
}

Core::Expected<void, std::string> PanelRegistry::DrawTheWindows(GameHudContext& context)
{
    const PanelTable& table = m_world.Runtime().panelTable;
    for (const PanelId window : WindowsInDrawOrder)
    {
        IPanel* panel = table.WindowOf(window);
        if (panel == nullptr)
            return Core::Unexpected(std::format("0x5f7440({:#x}): la ventana sin el panel que la dibuja", window));
        if (auto drawn = panel->Draw(window, context, *this); !drawn.HasValue())
            return drawn;
    }
    // 0x6579e0: 0x660830, the panels' dialog, which draws nothing while it is closed.
    IPanelDialog* dialog = table.Dialog();
    if (dialog == nullptr)
        return Core::Unexpected(std::string("0x660830: el diálogo de los paneles sin quien lo dibuje"));
    return dialog->DrawTheDialog(context);
}

void ResetTheCommands(DelegatedPanels& delegated)
{
    delegated.commands = 0;
    delegated.commandsWindow.target = -1;
    delegated.commandsWindow.chosen = -1;
    delegated.commandsWindow.states.fill(CommandReady);
}

std::int32_t PanelRegistry::WorldWidth()
{
    const auto open = [this](PanelId id) { return IsOpen(id); };
    std::int32_t width = OnePanelWorldWidth;
    bool decided = false;
    if (IsOpen(InventoryPanel) && std::ranges::any_of(SecondPanelsOfTheInventory, open))
    {
        width = TwoPanelWorldWidth;
        decided = true;
    }
    if (!decided)
    {
        // 0x5bb9ad..0x5bba0a: the pairs that give 260.
        if ((IsOpen(CharacterPanel) && IsOpen(QuestPanel)) || (IsOpen(CharacterPanel) && IsOpen(PetPanel)) ||
            (IsOpen(InventoryPanel) && IsOpen(TrainerPanel)) ||
            (IsOpen(InventoryPanel) && IsOpen(CastleSiegeListPanel) && HeroCanCraftAtTheCastle(m_world) &&
             m_state.delegated.castleSiegeListMode == InventoryCompanionMode))
        {
            width = TwoPanelWorldWidth;
        }
        else if (std::ranges::none_of(RightPanelsBeforeTheChips, open) && m_state.field78abb00 == 0 &&
                 std::ranges::none_of(RightPanelsAfterTheChips, open))
        {
            width = FullWorldWidth;
        }
    }
    // 0x5bbb86..0x5bbbb4: the siege weapon and the gate leave it at 450.
    if (m_state.delegated.siegeWeapon != 0 || m_state.delegated.siegeGate != 0)
        width = OnePanelWorldWidth;
    return width;
}

void PanelRegistry::PlayTheSounds() const
{
    Kernel::WorldRuntime& runtime = m_world.Runtime();
    runtime.RequestSound(FirstPanelSound);
    runtime.RequestSound(SecondPanelSound);
}
} // namespace Client::Ui
