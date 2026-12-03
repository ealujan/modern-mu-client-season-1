#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Ui/PanelRegistry.h"
#include "Protocol/Outgoing.h"

#include <cstdint>
#include <functional>
#include <string>

// The Dark Lord's pet window and the raven's label (06 § El A9 de las mascotas, "La ventana de la mascota"). The window
// step (0x424759) is in Hud/GameUi; what it draws comes from the 0x723960 table (WorldState::PetStats) and the hero's
// raven (ActorState::darkSpirit), which the A9 writes.
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Pets
{
struct PetWindowState;

// 0x424160(hero), which 0x5f7440 always calls (0x5f75e7), between the quests window and the 0x2000: the button and the
// frame (0x4249a0; with the character panel closed, only 0x723911 to 0; the back is 0x5ee220), with the window open tab
// 0 (0x424e40, the stats by 0x4149b0) or tab 1 (0x416670), and with a raven its label (vtable + 0xc, 0x4182e0 →
// 0x418460). Each own-record access draws 3848 rand() when it closes at 0, and the horse's damage opens skill 0x3e of
// Skill.bmd (60). The type-0 branch of 0x4149b0 without the orders (0x415869), which neither calls, cuts.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawThePetWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels, const PetWindowState& window);
// 0x400 in the session's registry: opening it, or the inventory with a Dark Lord (0x65c039), sends the raven and horse
// requests (C1 06 A9 00 00 01 and A9 01 00 08) with `send`.
class GAME_API PetPanels final : public Ui::IPanel
{
public:
    static constexpr Ui::PanelId Ids = Ui::PetPanel;
    static constexpr Ui::PanelId Windows = Ui::PetPanel;

    PetPanels(PetWindowState& window, std::function<void(Protocol::Outgoing)> send);

    [[nodiscard]] Core::Expected<void, std::string> Opened(Ui::PanelId id, std::uint32_t auxiliary,
                                                           const Ui::GameUiContext* frame) override;
    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override;

private:
    PetWindowState& m_window;
    std::function<void(Protocol::Outgoing)> m_send;
};

} // namespace Client::Pets
