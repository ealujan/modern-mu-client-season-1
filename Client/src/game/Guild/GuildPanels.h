#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Outgoing.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"

#include <cstdint>
#include <functional>
#include <string>

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::CastleSiege
{
struct CastleData;
} // namespace Client::CastleSiege

// The two guild windows and the panels' dialog in the registry (CL9 milestone 8; 06 § El gremio): what they do when
// closed (0x6522f0 and 0x6570b0) and the two functions that answer the dialog (0x4d6b60 and 0x653c00). What they send
// goes through `send` (the session's GameServer, in the clear).
namespace Client::Guild
{
struct GuildState;

// The guild packets' send (the session, or whatever the UI asks of it).
using GuildSender = std::function<void(Protocol::Outgoing)>;

// 0x4d6b60 (the 50: with 8 it accepts, C1 06 51 01; with any other reason, 00) and 0x653c00 (the E5: with 8, C1 08 E6
// with 1; with 0x10, with 0; with the others, nothing). Both return 1: the dialog closes. Without `send`, it stops.
[[nodiscard]] GAME_API Core::Expected<bool, std::string>
AnswerThePanelDialog(Kernel::WorldState& world, GuildState& guild, CastleSiege::CastleData& castle,
                     const GuildSender& send, Ui::PanelDialogOwner owner, std::uint32_t reason);

// 0x6522f0, the vtable + 0x2c of [0x7d536f0]: open, it closes it (+0x7c), goes back to tab 1 (+0x80 = 1, +0x84 = 0),
// plays 0x1c and cancels the dialog if it is its own (0x64fbd0: the open one is +0x428).
[[nodiscard]] Core::Expected<void, std::string> CloseTheGuildWindow(Kernel::WorldState& world, GuildState& guild,
                                                                    const GuildSender& send);

// 0x64fbd0: if the open panels' dialog (0x660340) is the guild window's (+0x428; both at 0 too), it cancels it
// (0x6603c0, with the answer of whoever opened it).
[[nodiscard]] Core::Expected<void, std::string> CancelTheGuildWindowDialog(Kernel::WorldState& world, GuildState& guild,
                                                                           const GuildSender& send);

// 0x6570b0, the vtable + 0x2c of [0x7d536f4]: open, it closes it; the hero with guild 1999 goes back to −1; plays
// 0x1c; 0x7d536e4, 0x7d536ec and 0x77f3b68 to 0; cancels the dialog if it is its own (0x654f50: +0x2a0 or +0x2a4) and
// sends C1 04 54 00.
[[nodiscard]] Core::Expected<void, std::string> CloseTheSecondGuildWindow(Kernel::WorldState& world, GuildState& guild,
                                                                          const GuildSender& send);

// The two guild windows (0x10 and 0x40000) and the panels' dialog in the session's registry: opening the guild asks
// for the list (C1 03 52), closing them is 0x6522f0 and 0x6570b0, their steps are 0x657977 and 0x657959, and the
// dialog's answer and step are AnswerThePanelDialog and 0x6605b0. Without `send`, whatever sends stops.
class GAME_API GuildPanels final : public Ui::IPanel, public Ui::IPanelDialog
{
public:
    static constexpr Ui::PanelId Ids = Ui::GuildPanel | Ui::SecondGuildPanel;
    static constexpr Ui::PanelId Windows = Ids;

    GuildPanels(Kernel::WorldState& world, GuildState& guild, CastleSiege::CastleData& castle, Chat::ChatRuntime& chat,
                GuildSender send);

    [[nodiscard]] Core::Expected<void, std::string> Opened(Ui::PanelId id, std::uint32_t auxiliary,
                                                           const Ui::GameUiContext* frame) override;
    [[nodiscard]] Core::Expected<bool, std::string> Closing(Ui::PanelId id, bool aux) override;
    [[nodiscard]] Core::Expected<void, std::string> Step(Ui::PanelId id, const Ui::GameUiContext& frame) override;
    [[nodiscard]] Core::Expected<void, std::string> Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                         Ui::PanelRegistry& panels) override;
    [[nodiscard]] Core::Expected<bool, std::string> Answer(Ui::PanelDialogOwner owner, std::uint32_t reason) override;
    [[nodiscard]] Core::Expected<void, std::string> StepTheDialog(const Ui::GameUiContext& frame) override;
    [[nodiscard]] Core::Expected<void, std::string> DrawTheDialog(Ui::GameHudContext& context) override;

private:
    Kernel::WorldState& m_world;
    GuildState& m_guild;
    CastleSiege::CastleData& m_castle;
    Chat::ChatRuntime& m_chat;
    GuildSender m_send;
};
} // namespace Client::Guild
