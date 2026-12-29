#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Ui/Dialogs.h"
#include "Ui/PanelDialog.h"
#include "Render/ReferenceScreen.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

// The game's panels (06 § HUD y ventanas, "Los paneles"): bits of [0x576352c] in immediate mode, not classes. The
// step handles them in 0x5ee140 and the HUD draws them with free functions. The registry reproduces their functions
// with the original's order of checks, because the trade (0x20) and NPC shop (0x10000) ones are bytes of the
// protection table and each check draws a rand(). Each id's state is a byte of its own or one that lives in another
// object (DelegatedPanels): an id whose owner is not ported stays closed and its check draws what it draws. What a
// panel does on opening or closing that belongs to another wave bails out with its address (decision 4 of the CL8
// plan).
namespace Client::Ui
{
struct GameHudContext;
struct GameUiContext;
class PanelRegistry;

using PanelId = std::uint32_t;

inline constexpr PanelId FriendsPanel = 0x1; // the old UI: 0x490a00(old+0x48)
inline constexpr PanelId MovePanel = 0x2;    // M, the /move window: mode 4 of 0x77f3b08
inline constexpr PanelId PartyPanel = 0x4;   // P
inline constexpr PanelId QuestPanel = 0x8;   // T
inline constexpr PanelId GuildPanel = 0x10;  // G
inline constexpr PanelId TradePanel = 0x20;  // byte protegido 0x7d53711
inline constexpr PanelId WarehousePanel = 0x40;
inline constexpr PanelId ClosedPanel = 0x80; // 0x659429: its branch always returns 0
inline constexpr PanelId ChaosBoxPanel = 0x100;
inline constexpr PanelId CommandsPanel = 0x200; // D
inline constexpr PanelId PetPanel = 0x400;
inline constexpr PanelId PersonalShopPanel = 0x800;    // the hero's own
inline constexpr PanelId EventNpcPanel = 0x1000;       // 0x7d53712 with 0x7d53714 at 0
inline constexpr PanelId Panel2000 = 0x2000;           // 0x7d53718, unidentified
inline constexpr PanelId SecondEventNpcPanel = 0x4000; // 0x7d53712 with 0x7d53714 at 1
inline constexpr PanelId TrainerPanel = 0x8000;        // the NPC of the 0x723c80 box
inline constexpr PanelId NpcShopPanel = 0x10000;       // byte protegido 0x7d53710
inline constexpr PanelId OtherShopPanel = 0x20000;     // someone else's personal shop
inline constexpr PanelId SecondGuildPanel = 0x40000;
inline constexpr PanelId CastleSiegePanel = 0x80000;
inline constexpr PanelId CastleSiegeListPanel = 0x100000;
inline constexpr PanelId SecondCastleSiegePanel = 0x200000;
inline constexpr PanelId SiegeWeaponPanel = 0x400000;       // 0x724598 at 1 (*inferred*: the siege weapon)
inline constexpr PanelId SecondSiegeWeaponPanel = 0x800000; // 0x724598 at 2
inline constexpr PanelId SiegeGatePanel = 0x1000000;        // 0x7245a0 (*inferred*: the gate)
inline constexpr PanelId CharacterPanel = 0x2000000;        // C
inline constexpr PanelId InventoryPanel = 0x4000000;        // I and V
// IsOpen(0): any of the bits 1..0x40000000, in that order, up to the first open one.
inline constexpr PanelId AnyPanel = 0;
// 0x657a90: CloseByMask(−1, 0).
inline constexpr PanelId AllPanels = 0xffffffffu;

// 0x659290 with 2: the /move window is overlay mode 4.
inline constexpr std::int32_t MoveOverlayMode = 4;

// A write of 4 to the overlay mode, which opens the /move window; `openings` counts it (PanelState::moveOpenings).
inline void OpenTheMoveOverlay(std::int32_t& overlayMode, std::uint32_t* openings)
{
    overlayMode = MoveOverlayMode;
    if (openings != nullptr)
        ++*openings;
}
// 0x5b0550: the F1 helps (1 and 2) and the chat item's (3).
inline constexpr std::int32_t FirstHelpMode = 1;
inline constexpr std::int32_t SecondHelpMode = 2;
inline constexpr std::int32_t ItemHelpMode = 3;

// 0x40a450 and 0x40a650: the twelve D commands, of which 0 is neither chosen nor drawn.
inline constexpr std::size_t CommandCount = 12;
// [0x6e592c]'s +0x14..+0x1f: a command's state that 0x406050 sets on each step and that entering the login and the
// selection leave so.
inline constexpr std::uint8_t CommandReady = 1;

// [0x6e592c] (0x40acd0 builds it in .data with +8 and +0x20 at −1): what the commands window keeps besides +4
// (DelegatedPanels::commands). The corner (+0xc and +0x10) goes in Kernel::HudState, like the other windows'.
struct CommandsWindowState
{
    // +8: whom the command goes to: 0x406050 sets it to −1 and, with a player two cells away or less, to the chosen one
    // (0x4060d0 and 0x4061a7); the commands that close the window set it back to −1 (0x406af7 and 0x4072b8).
    std::int32_t target = -1;
    // +0x14..+0x1f: 0x406050 sets them to 1 on each step, before looking at the chosen command. The drawing (0x40abe5)
    // gives a notice with 0, 0xff or 0xfe. *Inferred*: they start at 1, because entering the login (0x634bf0) and the
    // selection (0x634271) set them so before the game's first step; the constructor does not touch them.
    std::array<std::uint8_t, CommandCount> states{CommandReady, CommandReady, CommandReady, CommandReady,
                                                  CommandReady, CommandReady, CommandReady, CommandReady,
                                                  CommandReady, CommandReady, CommandReady, CommandReady};
    // +0x20: the command chosen with the click (0x40a50a), −1 with none.
    std::int32_t chosen = -1;
};

// The ids whose state lives in another object. MuRet does not have their owners: they stay at 0, closed, until their
// wave.
struct DelegatedPanels
{
    // 8: *(0x710148)+0x21383. IsOpen checks it non-zero and CanOpen opens nothing with 1.
    std::uint8_t quest = 0;
    // 0x10: 0x6522e0, the guild's +0x7c ([0x7d536f0], CL9 milestone 8). 0x6522d0 opens it and 0x6522f0 closes it.
    std::uint8_t guild = 0;
    // 0x200: [0x6e592c]'s +4, the commands window (D, CL8 milestone 6). Open opens it and CloseByMask and its close
    // button (0x40a58a) close it.
    std::uint8_t commands = 0;
    // The rest of [0x6e592c] that the commands' step (0x40a450) and drawing (0x40a650) read.
    CommandsWindowState commandsWindow{};
    // 0x400: 0x420cc0, 0x723911 at 2 (the pet). 0x424230 sets it back to 0 on each step with the character closed.
    std::uint8_t pet = 0;
    // 0x8000: 0x449bf0, 0x724580 > 0. With 3 (0x449c00), opening the inventory does not close it.
    std::int32_t trainer = 0;
    // 0x724584 (byte): the mix 0x44ae10 found in the trainer's box (1 or 2), which its mode 3 (0x44d010) and its
    // drawing (0x44d680) read; closing the trainer (0x4499b0) sets it to 0.
    std::uint8_t field724584 = 0;
    // 0x724585: 0x44ae10 sets it to 1 if the zen is not enough for the mix it found in the box. Nobody reads it
    // (Q-C956).
    std::uint8_t trainerZenShort = 0;
    // 0x40000: 0x6570a0, guild 2's +0x7c ([0x7d536f4], CL9 milestone 8). 0x657090 opens it and 0x6570b0 closes it.
    std::uint8_t secondGuild = 0;
    // 0x80000, 0x100000 and 0x200000: [0x7d536f8]+4, [0x7d536fc]+4 and [0x7d53700]+0x14 (Castle Siege, CL9.5).
    std::uint8_t castleSiege = 0;
    std::uint8_t castleSiegeList = 0;
    std::uint8_t secondCastleSiege = 0;
    // [0x7d536fc]+0x18: with 3 it goes along with the inventory.
    std::int32_t castleSiegeListMode = 0;
    // 0x400000 and 0x800000: 0x44dc10, 0x724598 at 1 or 2; non-zero, the world width is 450 (0x44dc20).
    std::uint8_t siegeWeapon = 0;
    // 0x1000000: 0x44f0f0, 0x7245a0; non-zero, the world width is 450 (0x44f100).
    std::uint8_t siegeGate = 0;
    // [0x7d53704] (0x65feb0; 0x6600d0 opens it from the packets, CL9 milestone 8). 0x657880 gives it the key first.
    PanelDialogState panelDialog{};
};

// The registry's bytes and the globals its functions write, all in .bss.
struct PanelState
{
    std::uint8_t inventory = 0;    // 0x7d53708
    std::uint8_t character = 0;    // 0x7d53709
    std::uint8_t party = 0;        // 0x7d5370a
    std::uint8_t warehouse = 0;    // 0x7d5370d
    std::uint8_t chaosBox = 0;     // 0x7d5370e
    std::uint8_t personalShop = 0; // 0x7d5370f, the one of 0x800 and 0x20000
    // 0x7d53710 and 0x7d53711 live in the protection table: each check opens and closes them, and the close that leaves
    // the count at 0 draws a rand() (06 § La tabla de protección).
    std::uint8_t npcShop = 0;
    std::uint8_t npcShopDepth = 0;
    std::uint8_t trade = 0;
    std::uint8_t tradeDepth = 0;
    std::uint8_t eventNpc = 0;     // 0x7d53712
    std::uint8_t eventNpcKind = 0; // 0x7d53714
    std::uint8_t panel2000 = 0;    // 0x7d53718
    // 0x77f3b08, 0x5b0550's overlay mode.
    std::int32_t overlayMode = 0;
    // MuRet's: counts the openings of the /move window (overlay mode 4), so that its document's zones start over.
    std::uint32_t moveOpenings = 0;
    // 0x77f3b0c: the mode 3 help's item, as an Item.bmd slot. The chat item help writes it (0x576939).
    std::int32_t helpItem = 0;
    // 0x78abb00: CanOpen opens nothing with a value other than 0, the world width counts it as a panel and SendMove
    // sends C1 03 97 (CL9.5). Closing the inventory sets the others to 0 (0x659250..0x65926a).
    std::int32_t field78abb00 = 0;
    std::int32_t field78abb04 = 0;
    // 0x78abb08: a byte of panel 0x2000, which its step (0x5e74f0, CL9) flips and which opening it (0x65b259), closing
    // it (0x658bea) and the no of the dialog of 0x78abb14's 4 (0x5d9c56) set to 0.
    std::uint8_t field78abb08 = 0;
    std::uint8_t field78abb09 = 0;
    // 0x78abb0c: the repair mode (1 or 2) the cursor draws (06 § El cursor). Entering the world and map changes also
    // set it to 0.
    std::int32_t repairMode = 0;
    // 0x78abb27: what goes with the repair mode, 2 with the mode on and 0 off (B and R, 0x5a4f1c and 0x5a54e1).
    std::uint8_t repairCursor = 0;
    DelegatedPanels delegated{};
};

// What a module does with the panels it owns besides the registry's bytes: the registry keeps the original's order,
// its checks and their rand(), and calls the panel where the original calls the owner's function. Session::GamePanelSet
// registers one per module, once per session.
class GAME_API IPanel
{
public:
    IPanel() = default;
    IPanel(const IPanel&) = delete;
    IPanel& operator=(const IPanel&) = delete;
    IPanel(IPanel&&) = delete;
    IPanel& operator=(IPanel&&) = delete;
    virtual ~IPanel() = default;

    // The case of 0x6599a0 once the mask closed the rest. `frame` is the UI step's, nullptr outside it.
    [[nodiscard]] virtual Core::Expected<void, std::string> Opened(PanelId id, std::uint32_t auxiliary,
                                                                   const GameUiContext* frame);
    // The case of 0x657ab0 with `id` open: false if it stays open.
    [[nodiscard]] virtual Core::Expected<bool, std::string> Closing(PanelId id, bool aux);
    // 0x65cb7a..0x65cb9d: what closing a panel that does not close shows.
    [[nodiscard]] virtual Core::Expected<void, std::string> Refused(PanelId id);
    // 0x657930 with `id` open.
    [[nodiscard]] virtual Core::Expected<void, std::string> Step(PanelId id, const GameUiContext& frame);
    // 0x5f7440 and 0x6579e0: what the HUD draws in `window`'s turn, with the drawing's registry.
    [[nodiscard]] virtual Core::Expected<void, std::string> Draw(PanelId window, GameHudContext& context,
                                                                 PanelRegistry& panels);
};

// The panels' dialog ([0x7d53704]): the function of whoever opened it (0x4d6b60, 0x653c00 or the castle's), which
// 0x6603c0, 0x660410 and 0x6605b0 call, and its step in the UI step (0x6605b0).
class GAME_API IPanelDialog
{
public:
    IPanelDialog() = default;
    IPanelDialog(const IPanelDialog&) = delete;
    IPanelDialog& operator=(const IPanelDialog&) = delete;
    IPanelDialog(IPanelDialog&&) = delete;
    IPanelDialog& operator=(IPanelDialog&&) = delete;
    virtual ~IPanelDialog() = default;

    [[nodiscard]] virtual Core::Expected<bool, std::string> Answer(PanelDialogOwner owner, std::uint32_t reason) = 0;
    [[nodiscard]] virtual Core::Expected<void, std::string> StepTheDialog(const GameUiContext& frame) = 0;
    // 0x660830, last in 0x6579e0.
    [[nodiscard]] virtual Core::Expected<void, std::string> DrawTheDialog(GameHudContext& context) = 0;
};

// Which module's panel answers each id, and the dialog's: [0x576352c]'s owners in the session. They belong to the
// session that registered them, so a copy of the world starts without them and an assignment keeps its own.
class GAME_API PanelTable
{
public:
    PanelTable() = default;
    PanelTable(const PanelTable& other) noexcept;
    PanelTable& operator=(const PanelTable& other) noexcept;
    PanelTable(PanelTable&& other) noexcept;
    PanelTable& operator=(PanelTable&& other) noexcept;
    ~PanelTable() = default;

    // `panel` answers every id of the mask `ids`.
    void Register(PanelId ids, IPanel& panel);
    // `panel` draws the window of every id of the mask `windows`, which another module's panel may answer.
    void RegisterTheWindows(PanelId windows, IPanel& panel);
    void Unregister(const IPanel& panel);
    void RegisterTheDialog(IPanelDialog* dialog);
    [[nodiscard]] IPanel* PanelOf(PanelId id) const;
    [[nodiscard]] IPanel* WindowOf(PanelId window) const;
    [[nodiscard]] IPanelDialog* Dialog() const;

private:
    std::array<IPanel*, 32> m_panels{};
    std::array<IPanel*, 32> m_windows{};
    IPanelDialog* m_dialog = nullptr;
};

// 0x661b90: an item on the cursor (0x7879fbc) or in one of the 32 slots of the chaos box (0x7d2d380..0x7d2dc80), by
// the type WORD and not by occupied.
[[nodiscard]] GAME_API bool CastleSeniorBusy(const Kernel::WorldState& world);
// 0x6689d0: the hero with +0x1f2 ≥ 0 and the guild master's status (+0x368 at 0x80).
[[nodiscard]] GAME_API bool HeroCanCraftAtTheCastle(const Kernel::WorldState& world);

// The registry's functions over the world: its bytes (Kernel::WorldState::Panels), the session's panels
// (Kernel::WorldState::PanelTable) and what they read live, as the original reads its globals: the map (0x6c9dd0),
// the cursor item (0x7879fbc), the hero (+0x1d4 & 7 and 0x6689d0) and the requested exit (0x576793c). `frame` is the UI
// step's: opening the friends and the object panels' step need it.
class GAME_API PanelRegistry
{
public:
    PanelRegistry(Kernel::WorldState& world, Crt::CrtRandom& random, const GameUiContext* frame = nullptr);
    explicit PanelRegistry(const GameUiContext& frame);

    // 0x659290. Only 0x20 and 0x10000 draw a rand(); with 0 it walks the bits.
    [[nodiscard]] bool IsOpen(PanelId id);
    // 0x659860.
    [[nodiscard]] bool CanOpen(PanelId id);
    // 0x6599a0(id, aux): false if it did not try; true with the two sounds even if the case failed (Q-C445).
    [[nodiscard]] Core::Expected<bool, std::string> Open(PanelId id, std::uint32_t auxiliary = 0);
    // 0x65cae0(id, 0): false if it was closed, without sounds.
    [[nodiscard]] Core::Expected<bool, std::string> Close(PanelId id);
    // 0x65cae0(id, aux): `aux` reaches 0x657ab0; only the trade reads it (with 1, without the 3D: 0x4d5906).
    [[nodiscard]] Core::Expected<bool, std::string> Close(PanelId id, bool aux);
    // 0x657ab0(mask, 0): the 26 checks in their fixed order, each only if it is in the mask.
    [[nodiscard]] Core::Expected<bool, std::string> CloseByMask(PanelId mask);
    [[nodiscard]] Core::Expected<bool, std::string> CloseByMask(PanelId mask, bool aux);
    // 0x657880(vk): Esc closes the open one with the lowest bit.
    [[nodiscard]] Core::Expected<bool, std::string> PanelKey(std::int32_t virtualKey);
    // 0x657a90: all of them, and the panel dialog (0x6603c0, which does nothing when closed).
    [[nodiscard]] Core::Expected<void, std::string> CloseAll();
    // 0x657930: the panel dialog, the two guilds and Castle Siege.
    [[nodiscard]] Core::Expected<void, std::string> StepTheObjectPanels();
    // 0x5f7440's windows in its order, then 0x6579e0's and the panels' dialog: each one through the panel that draws
    // it, which checks whether it is open.
    [[nodiscard]] Core::Expected<void, std::string> DrawTheWindows(GameHudContext& context);
    // 0x5bb8d0: in 640-wide pixels: 640 without panels, 450 with one on the right and 260 with two.
    [[nodiscard]] std::int32_t WorldWidth();
    // The function of whoever opened the panels' dialog; empty without one, and then answering it bails out.
    [[nodiscard]] PanelDialogAnswer DialogAnswer() const;

private:
    void PlayTheSounds() const;
    [[nodiscard]] IPanel* PanelOf(PanelId id) const;
    [[nodiscard]] bool IsAnyOpen();
    // 0x6599a0's cases: false for an id without one.
    [[nodiscard]] Core::Expected<bool, std::string> OpenTheCase(PanelId id, std::uint32_t auxiliary, PanelId mask);
    [[nodiscard]] Core::Expected<bool, std::string> OpenTheInventory(std::uint32_t auxiliary, PanelId mask);
    [[nodiscard]] Core::Expected<void, std::string> OpenTheTrade();
    [[nodiscard]] Core::Expected<void, std::string> OpenTheShop(PanelId id, std::uint32_t auxiliary);
    void OpenPanel2000();
    [[nodiscard]] Core::Expected<void, std::string> OpenTheEventNpc(PanelId id);
    [[nodiscard]] Core::Expected<void, std::string> OpenThePet(PanelId id, std::uint32_t auxiliary);
    [[nodiscard]] Core::Expected<bool, std::string> OpenTheCharacter(std::uint32_t auxiliary, PanelId mask);
    // 0x6599a0's case of a panel whose owner does the rest once the mask closed the others.
    [[nodiscard]] Core::Expected<void, std::string> OpenedByItsOwner(PanelId id, std::uint32_t auxiliary);
    // The same, and then the panel's byte to 1.
    [[nodiscard]] Core::Expected<void, std::string> OpenedByItsOwner(PanelId id, std::uint32_t auxiliary,
                                                                     std::uint8_t& opened);
    // 0x65cae0's pairs: the second closes only if the first did.
    [[nodiscard]] Core::Expected<bool, std::string> CloseOneThenTheOther(PanelId first, PanelId second, bool aux);
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheCastleSiegeList(bool aux);
    // 0x657ab0's check of one open panel: false only for an NPC window that did not close.
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheCase(PanelId id, bool aux);
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheTrade(bool aux);
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheShop(PanelId id, bool aux);
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheQuests(bool aux);
    void CloseTheInventory();
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheEventNpc(PanelId id, bool aux);
    // 0x657ab0's case of a panel whose owner closes it.
    [[nodiscard]] Core::Expected<bool, std::string> ClosedByItsOwner(PanelId id, bool aux);
    // 0x6599a0 with 0x40, 0x100 and 0x10000: with the rest closed, the outside part, the inventory and the panel's
    // byte.
    [[nodiscard]] Core::Expected<void, std::string> OpenTheNpcWindow(PanelId id, PanelId mask);
    // 0x657ab0 with 0x40, 0x100, 0x8000 and 0x10000 open: false if it did not close.
    [[nodiscard]] Core::Expected<bool, std::string> CloseTheNpcWindow(PanelId id);

    Kernel::WorldState& m_world;
    Crt::CrtRandom& m_random;
    const GameUiContext* m_frame;
    PanelState& m_state;
    DialogState& m_dialogs;
};

// What the original repeats in five places on [0x6e592c]: +4 to 0, +8 and +0x20 to −1 and the twelve states to 1.
// CloseByMask (0x65897a..0x658999), the close button (0x40a58a..0x40a5a1) and entering the selection (0x634271) and
// the login (0x634bf0); the fifth, the Chaos Castle map change (0x4c7b34), bails out earlier in MuRet (0x4906a0).
void ResetTheCommands(DelegatedPanels& delegated);

// 0x5bb8d0
inline constexpr std::int32_t FullWorldWidth = Render::ReferenceWidth;
inline constexpr std::int32_t OnePanelWorldWidth = 0x1c2;
inline constexpr std::int32_t TwoPanelWorldWidth = 0x104;
// WorldWidth for what MuRet places and the original does not ask: the rand() of its queries goes to a sequence of its
// own, and the game's stays as it was.
[[nodiscard]] GAME_API std::int32_t WorldWidthOf(Kernel::WorldState& world);
} // namespace Client::Ui
