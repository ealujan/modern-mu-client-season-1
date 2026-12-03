#pragma once

#include "Core/Expected.h"
#include "Core/PixelPoint.h"
#include "GameApi.h"
#include "Protocol/Outgoing.h"
#include "Items/InventoryMoves.h"
#include "Ui/PanelRegistry.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

// The NPC windows on the scene side (CL9 milestone 6): what opening and closing the warehouse, the chaos box and the
// shop does outside the panels (0x6599a0 and 0x657ab0) and what the windows send; the incoming packets are in
// Npc/In/NpcReplies. Contract: Client/docs/research/04-protocolo.md, "Las ventanas de los NPC".
namespace Client::Crt
{
class CrtRandom;
}

namespace Client::ChaosMix
{
struct ChaosMixState;
} // namespace Client::ChaosMix

namespace Client::Items
{
struct ItemsState;
} // namespace Client::Items

namespace Client::Kernel
{
class WorldState;
struct CastleTaxes;
} // namespace Client::Kernel

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Npc
{
struct NpcWindowState;

// The states the NPC windows read and write besides the world: their own, the inventory's, the chaos box's and the
// castle's taxes (0x78aba30 and 0x78aba34).
struct NpcWindowStates
{
    NpcWindowState& npc;
    Items::ItemsState& items;
    ChaosMix::ChaosMixState& chaosMix;
    const Kernel::CastleTaxes& taxes;
};

// Sending a window packet through the session (WorldEntryResources::sendNpcWindowPacket). Whoever builds it draws the
// C3's rand() first.
using NpcWindowSender = std::function<Core::Expected<void, std::string>(Protocol::Outgoing)>;

// What the wiring of 0x6599a0 and 0x657ab0 reads: the world, the rand() and, for 0x5be150 and 0x555190, the inventory
// services.
struct NpcWindowContext
{
    Kernel::WorldState& world;
    const NpcWindowStates& states;
    Crt::CrtRandom& random;
    const Items::InventoryServices& services;
    const NpcWindowSender& send;
};

// NpcPanels::Opened. 0x40: 0x6c932f and 0x78abb20 at 0 (0x659f8d..0x659f94). 0x100: 0x7d2dc9d at 0,
// the C1 04 BD 09 with the XOR32 in the clear (0x65a94f..0x65ac07) and 0x7d2dc80 at 0 (0x65ac28). 0x8000: 0x449940(1)
// (0x65be8b), the trainer's mode 1 and its box empty.
[[nodiscard]] Core::Expected<void, std::string> NpcWindowOpened(const NpcWindowContext& context, Ui::PanelId id);

// NpcPanels::Closing. 0x40 (0x65852b..0x65871d): with the 24's lock (0x78abb39), false; otherwise, the
// grid at 0x78a7070 empty, 0x5be150 with an item on the cursor, the C1 03 82 in the clear and 0x6c932f at 0. 0x100
// (0x658741..0x658961): with something in the box (0x5e3c20) or on the cursor, error text 593 and false; otherwise, the
// C1 03 87 in the clear and the grid at 0x7d2d380 empty. 0x8000 (0x658dda..0x658dfd): with something in the trainer
// box (0x449c10), error text 1211 and false; otherwise, 0x4499b0 (PetTrainer/PetTrainer.h). 0x10000 (0x659063..): the
// C1 03 31 in the clear and the grid at 0x78a7070 empty; the registry already lowered the protected byte.
[[nodiscard]] Core::Expected<bool, std::string> NpcWindowClosing(const NpcWindowContext& context, Ui::PanelId id);

// 0x4d28a9..0x4d28f6: where 0x4d1e00 sends the cursor with SetCursorPos, from the mouse in 640 × 480 (0x7d3682c and
// 0x7d36828) and the screen size (0x6d5d60 and 0x6d5d64): x = (260 · mx / 640, signed) · width / 640 and
// y = height · my / 480, unsigned. The 37's (0x4d55bd..0x4d562b) is the same.
[[nodiscard]] GAME_API Core::PixelPoint NpcTalkCursorWarp(std::int32_t mouseX, std::int32_t mouseY,
                                                          std::int32_t screenWidth, std::int32_t screenHeight);

// 0x5c4472..0x5c4a89, from 0x5c4110 with the repair mode: the click consumed, the C3's two rand() and the C1 05 34
// with the slot (row · columns + column + 12) and 0x78abb10.
[[nodiscard]] Core::Expected<void, std::string> SendRepair(Crt::CrtRandom& random, const NpcWindowSender& send,
                                                           std::uint8_t position, std::uint8_t requestPosition);
// The NPC windows in the session's registry: the warehouse (0x40), the chaos box (0x100), the trainer (0x8000) and the
// NPC shop (0x10000), opened and closed with NpcWindowOpened and NpcWindowClosing over the world, the rand(), the
// inventory services and `send`.
class GAME_API NpcPanels final : public Ui::IPanel
{
public:
    static constexpr Ui::PanelId Ids = Ui::WarehousePanel | Ui::ChaosBoxPanel | Ui::TrainerPanel | Ui::NpcShopPanel;
    static constexpr Ui::PanelId Windows =
        Ui::NpcShopPanel | Ui::ChaosBoxPanel | Ui::TrainerPanel | Ui::WarehousePanel | Ui::Panel2000;

    NpcPanels(Kernel::WorldState& world, NpcWindowStates states, Crt::CrtRandom& random,
              Items::InventoryServices services, NpcWindowSender send);

    [[nodiscard]] Core::Expected<void, std::string> Opened(Ui::PanelId id, std::uint32_t auxiliary,
                                                           const Ui::GameUiContext* frame) override;
    [[nodiscard]] Core::Expected<bool, std::string> Closing(Ui::PanelId id, bool aux) override;
    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override;

private:
    Kernel::WorldState& m_world;
    NpcWindowStates m_states;
    Crt::CrtRandom& m_random;
    Items::InventoryServices m_services;
    NpcWindowSender m_send;
};

// 0x657ab0 empties the grids like this: the type at 0xffff and +0x3c at 0, nothing more (0x658545..0x658557,
// 0x658914..0x658926).
void EmptyTheGrid(std::span<Kernel::ItemState> cells);

// 0x555190 through the chat: message `text` of `type`. Without the chat, an error that names `where`.
[[nodiscard]] Core::Expected<void, std::string>
ShowTheMessage(const Items::InventoryServices& services, std::size_t text, std::int32_t type, std::string_view where);
} // namespace Client::Npc
