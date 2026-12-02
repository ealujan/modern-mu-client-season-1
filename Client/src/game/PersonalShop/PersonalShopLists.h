#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Social/SocialEvents.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/PersonalShopState.h"

#include <cstdint>
#include <string>

// The personal shops' item lists (CL9 milestone 7, phase 4; 04 § Las tiendas personales and 06 § Lo social en
// pantalla, "Las tiendas personales"): opening and closing the two windows (0x800, the own one, and 0x20000, the
// other's) and the price maps (0x7245e4 and 0x7245e0, from slot to price); the incoming 3F 01, 05, 06 and 0x13 are in
// PersonalShop/In/ShopReplies. The window's step (0x5ea290), what the mouse does over the grids (0x5c5110, 0x5c5242 and
// 0x5dec19) and the answers to its warnings are in PersonalShop/PersonalShopWindow (phase 5); its draw (0x5f3030), in
// Hud/GameInventoryHud (phase 6a).
namespace Client::Crt
{
class CrtRandom;
}

namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::PersonalShop
{

// 0x65ac65..0x65b21d (0x800) and 0x65b33a..0x65ba37 (0x20000), after opening the inventory: with 0x6c931c other than
// −1, the C1 04 F3 10 in C3 (two rand(), the padding and the serial); the two maps if neither was there (it builds them
// together, and only the return to the selection, ResetThePersonalShops, releases them); 0x6c931c at 1 (the own one)
// or 2 (the other's).
[[nodiscard]] Core::Expected<void, std::string> OpenThePersonalShop(Kernel::WorldState& world, Crt::CrtRandom& random,
                                                                    Ui::PanelId id,
                                                                    const Social::GamePacketSender& send);

// 0x5eb020, on closing either of the two: with 0x6c931c at 2, the own shop's grid comes back from its copy (0x78a6768
// → 0x78ab0b8), the window's title (0x78aba64) goes back to the hero's sign's (0x451810 and 0x451860) or stays empty,
// and with the owner's key (0x78a6514) other than 0, the 3F 07 in C3. Then, with dialog 0x91 or the 0x94 with
// 0x78abb14 at 5, dialog 0 (0x6236f0); 0x6c931c at −1 and the owner's copy (0x78a6320) zeroed.
[[nodiscard]] Core::Expected<void, std::string> CloseThePersonalShop(Kernel::WorldState& world, Crt::CrtRandom& random,
                                                                     const Social::GamePacketSender& send);

// 0x800 and 0x20000 in the session's registry: OpenThePersonalShop and CloseThePersonalShop with `send`.
class GAME_API PersonalShopPanels final : public Ui::IPanel
{
public:
    static constexpr Ui::PanelId Ids = Ui::PersonalShopPanel | Ui::OtherShopPanel;

    PersonalShopPanels(Kernel::WorldState& world, Crt::CrtRandom& random, Social::GamePacketSender send);

    [[nodiscard]] Core::Expected<void, std::string> Opened(Ui::PanelId id, std::uint32_t auxiliary,
                                                           const Ui::GameUiContext* frame) override;
    [[nodiscard]] Core::Expected<bool, std::string> Closing(Ui::PanelId id, bool aux) override;

private:
    Kernel::WorldState& m_world;
    Crt::CrtRandom& m_random;
    Social::GamePacketSender m_send;
};

// 0x5eb960, through 0x657690's jmp at the end of 0x657670 (the return to the selection, 0x4c26e7): 0x78aba50 at 0,
// 0x6c931c at −1, 0x78aba60 at 0 and the title (0x78aba64) empty; the signs (0x4514a0 on 0x7245c8, which touches
// neither the draw count nor whether they are drawn) and the two price maps (0x4c0340 and the delete of 0x7245e4 and
// 0x7245e0, which stay at 0: the next Open builds them again). No rand(). The owner's copy (0x78a6320), the saved grid
// (0x78a6768) and the windows' corner stay as they were.
void ResetThePersonalShops(Kernel::PersonalShopState& shops);
} // namespace Client::PersonalShop
