#pragma once

#include "CastleSiege/CastleWindowView.h"
#include "Core/PixelSize.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WorldState.h"
#include "Scenes/GameScene.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The castle's windows (interface step 6, family 8): a game scene where each recorded state is opened by the server's
// packets and the game's own clicks, the windows' turn on its own batch, and what a press on them can change
// (data/castle/).
namespace Client::Tests
{
// What a press does not set and the draw reads.
struct CastleInputs
{
    // In the Right canvas's reference units.
    Ui::Point mouse{};
};

// One state's turn: the quads the game draws (none), the batch after it, and what it leaves (with each drawn text's
// bytes and each measured one's).
struct CastleDrawn
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff out{};
    std::string after;
};

// The guild a B2 00 names and the times it carries.
struct CastleStateFields
{
    std::int8_t state = 1;
    std::string_view ownerGuild = "Teros";
    std::string_view ownerMaster = "Ceibo";
    std::uint32_t remaining = 93784;
};

namespace Packets
{
// B2 00 with result 1: it opens the registration window and keeps the state.
[[nodiscard]] std::vector<std::byte> CastleState(const CastleStateFields& fields);
// B2 03 with result 1: the guild's registration and its marks.
[[nodiscard]] std::vector<std::byte> CastleRegistration(std::uint32_t marks, bool gaveUp);
// B2 04 with result 1.
[[nodiscard]] std::vector<std::byte> CastleMarks(std::uint32_t marks);
// B2 05, 06 and 07 with result 1.
[[nodiscard]] std::vector<std::byte> CastleBought(std::uint32_t type, std::uint32_t index);
[[nodiscard]] std::vector<std::byte> CastleRepaired(std::uint32_t type, std::uint32_t index, std::uint32_t life,
                                                    std::uint32_t maxLife);
[[nodiscard]] std::vector<std::byte> CastleUpgraded(std::uint32_t type, std::uint32_t index, std::uint32_t kind,
                                                    std::uint32_t value);
// B2 08 with result 1: the two taxes and the castle's money.
[[nodiscard]] std::vector<std::byte> CastleTaxInfo(std::uint8_t chaos, std::uint8_t store, std::uint64_t money);
// B2 09 with result 1: which (1 chaos, 2 store, 3 the hunting zone) and the value.
[[nodiscard]] std::vector<std::byte> CastleTaxRate(std::uint8_t kind, std::uint32_t value);
// B2 10 with result 1.
[[nodiscard]] std::vector<std::byte> CastleMoneyOut(std::uint64_t money);
// B2 1F with result 1.
[[nodiscard]] std::vector<std::byte> CastleHuntGate(bool allowed);
} // namespace Packets

// A game scene in Lorencia with what a castle state's opener reaches.
class CastleScene : public GuiScene
{
public:
    [[nodiscard]] Kernel::WorldState& MutableWorld()
    {
        return *m_world;
    }
    // A packet of the server, as the session takes it.
    void Packet(std::vector<std::byte> plain)
    {
        Receive(std::move(plain));
    }
    // The left button pressed on a point of the Right canvas and not let go, for one frame.
    void Hold(Ui::Point point);
    // The mouse on a point of the Right canvas, the left button clicked, and a frame for each.
    void Click(Ui::Point point);
    // Every castle window and dialog shut, the inventory and the chaos box's grid empty, the hero without guild, zen or
    // level and the clicks, the DC and the inputs at their start.
    void Clear();
    // The hero in guild "Talas" with that post and alliance, at level 120.
    void TheGuild(std::uint8_t status, std::string_view alliance);
    // The hero's zen: no castle packet sets it.
    void TheZen(std::uint32_t zen);
    // The open windows' turn on a batch of its own that starts as a frame's. The views go to `ports`; without them,
    // they are taken as their documents would, keeping their texts.
    [[nodiscard]] CastleDrawn DrawThePiece(Core::PixelSize screen, const CastleSiege::CastlePorts* ports = nullptr);

    // The batch a real frame holds when the castle windows' turn of stage 18 starts (CastleRecordingTest pins it):
    // the inventory beside the craft tab leaves it in alpha; with no inventory it is opaque.
    [[nodiscard]] BatchHandOff Entry() const;

    CastleInputs inputs{};

protected:
    void TheWorld() override;
    // The set tables, which the tooltips of the craft tab's items read.
    Scenes::GameChatTables ChatTables() override;

private:
    bool m_held = false;
    Ui::GameUiState m_savedUi{};
    Kernel::MouseState m_savedMouse{};
    Kernel::HudState m_savedHud{};
    Kernel::NpcGrids m_savedGrids{};
    Kernel::ActorState m_savedHero{};
};

struct CastleState
{
    std::string name;
    // The packets and then the inputs, on a CastleScene.
    std::function<void(GuiScene&)> open;
    // The state it must equal, if the code cannot tell them apart.
    std::string sameAs{};
};

[[nodiscard]] std::span<const CastleState> CastleStates();

// Senior's states that no packet reaches, each set by hand, where its document has to decide: the forbidden tab open,
// a tab of no number (with and without the close button's help), and a record of no type and a statue among the gates.
[[nodiscard]] std::span<const CastleState> CastleHandSetStates();

// The three windows' boxes, each button's place and state, the taxes and the server's, the selected gate and statue,
// the lists, the edited fee, the panels' dialog, the clicks, the NPC corner, the DC and what the hero types.
[[nodiscard]] std::string CastleProbe(const GuiScene& scene);

struct CastleNpcOptions
{
    // The record index, of gates and of statues, that is not there; 0, all are.
    std::uint32_t dead = 0;
    // The life, defense and recovery level of every record, with its life full; -1, each with its own and part of it.
    std::int32_t level = -1;
};

// B3 with the six gates and the four statues, records 1 to 6 and 1 to 4.
[[nodiscard]] std::vector<std::byte> CastleNpcs(CastleNpcOptions options = {});
} // namespace Client::Tests
