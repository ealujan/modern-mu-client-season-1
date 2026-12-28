#pragma once

#include "Core/PixelSize.h"
#include "Events/EventNoticeView.h"
#include "Kernel/ActorState.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"
#include "scenes/test_game_t16_support.h"
#include "support/EventMaps.h"
#include "support/GuiAudit.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Crywolf's interface and contract and the event notices (interface step 6, family 8): a game scene where each
// recorded state is opened by the server's packets and the game's own openers, the whole HUD and the event time after
// it on a batch of their own cut at each piece's seams, and what a press can change (data/notices/).
namespace Client::Tests
{
enum class NoticePiece : std::uint8_t
{
    // Stage 11: the event object's countdown, and the castle's points and time.
    EventObject,
    // Stage 21: Crywolf's results, notice and defense state.
    Crywolf,
    // Stage 26: Crywolf's contract.
    Contract,
    // 0x637668, after the HUD: the event time and the war's outcome.
    Time,
};

// What a packet does not set and the draw reads. The mouse is in the Hud canvas's units.
struct NoticeInputs
{
    Ui::Point mouse{-100, -100};
    float worldClock = 0.0f;
    // The frame's GetTickCount less the clock the piece counts from: the countdown's +0xc, or Crywolf's 0x7239f4.
    std::uint32_t elapsed = 0;
};

// What the event notices' ports were given: their documents draw these.
struct HeldNoticeViews
{
    std::optional<Events::CountdownView> countdown{};
    std::optional<Events::CastlePointsView> points{};
    std::optional<Events::EventTimeView> time{};
    // The layers in the order they were shown.
    std::vector<Events::NoticeLayer> layers{};
};

[[nodiscard]] inline Events::NoticeViews ViewsOf(const HeldNoticeViews& held, Events::NoticeLayer layer)
{
    Events::NoticeViews views;
    if (layer == Events::NoticeLayer::Countdown && held.countdown)
        views.countdown = &*held.countdown;
    if (layer == Events::NoticeLayer::CastlePoints && held.points)
        views.points = &*held.points;
    if (layer == Events::NoticeLayer::EventTime && held.time)
        views.time = &*held.time;
    return views;
}

// One state's draw of one piece, between its seams of the HUD's frame. The notices draw no quads of their own: `shown`
// is what their documents draw.
struct NoticeDrawn
{
    HeldNoticeViews shown{};
    std::vector<DrawnVertex> vertices;
    // The batch when the piece starts drawing and the one it leaves.
    BatchHandOff in{};
    BatchHandOff out{};
    // Crywolf's two pieces: the batch when the next piece asks its ports (the meters after stage 22's chat input, the
    // main bar after the UI's 3D and the grids), where their seam is.
    std::optional<BatchHandOff> next{};
    // The batch the piece leaves when it gets one unlike any of the game's, and what it then leaves in the DC.
    BatchHandOff seededOut{};
    std::string seededDc;
    // What the draw leaves: the rand() calls, the DC, the probe and each text in hex with its mode and font. For
    // Crywolf's two pieces the rand() calls and the DC are read at the next piece's seam, so they hold what is drawn
    // until then (the UI's 3D and grids, the chat's input); `seededDc` is the piece's own.
    std::string after;
};

class NoticeScene : public GuiScene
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
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }
    // The open dialog's step alone, with a click pending at (x, y): for a dialog whose drawing is not ported (0xa7).
    // The click stays as the step left it.
    void StepTheDialog(int x, int y);
    // The hero walks to another map as the server moves him (1C).
    void GoTo(std::uint8_t map)
    {
        Teleport(map, T16::HomeX, T16::HomeY);
    }
    // Every piece shut and at its start, on that map with the hero at home.
    void Clear(std::uint8_t map);
    // The hero's class and the own record's level.
    void TheHero(std::uint8_t characterClass, std::uint16_t level);
    // Crywolf's drawing run `frames` times with the clock `elapsed` after 0x7239f4, on a batch that is thrown away:
    // its counters move only when it draws.
    void DrawCrywolf(int frames, std::uint32_t elapsed = 0);
    // The altar `altar` (0 to 4) clicked (0x567b36), with the key 0x13c + altar.
    void ClickTheAltar(int altar);
    // The contract's step with the left button down over the point (0x435bd0).
    void PressTheContract(Ui::Point point);
    [[nodiscard]] NoticeDrawn DrawThePiece(NoticePiece piece, Core::PixelSize screen);

    NoticeInputs inputs{};

protected:
    std::optional<EntryMap> StartsIn() const override
    {
        return EntryMap{.map = 0};
    }
    void TheWorld() override;

private:
    // Crywolf's or the contract's own draw from the batch `in`, without the rest of the HUD, and what it leaves put
    // back.
    [[nodiscard]] NoticeDrawn DrawAlone(NoticePiece piece, Core::PixelSize screen, const BatchHandOff& in, bool seeded);
    // The whole HUD with the piece's seams.
    void RunTheHud(NoticePiece piece, Core::PixelSize screen, bool seeded, NoticeDrawn& drawn);

    Kernel::CrywolfGlobals m_savedCrywolf{};
    Kernel::ActorState m_savedHero{};
    Kernel::GuildBattle m_savedBattle{};
    Kernel::HudState m_savedHud{};
    Kernel::MouseState m_savedMouse{};
    Ui::GameUiState m_savedUi{};
    std::uint8_t m_savedClass = 0;
    std::uint16_t m_savedLevel = 0;
    std::uint8_t m_savedAreaValue = 0;
};

struct NoticeState
{
    std::string name;
    NoticePiece piece = NoticePiece::EventObject;
    std::function<void(NoticeScene&)> open;
    // The state it must equal, if the code cannot tell them apart.
    std::string sameAs{};
};

[[nodiscard]] std::span<const NoticeState> NoticeStates();
// The state whose drawing quads.txt holds for `name`: itself, or the last of its chain of twins.
[[nodiscard]] std::string RootOf(std::string name);

// The whole of Crywolf's interface, the event object, the trap area, the event time, the outcome, the dialog, the
// clicks, and the DC.
[[nodiscard]] std::string NoticeProbe(const GuiScene& scene);

namespace Packets
{
// BD 00: the event's state and stage.
[[nodiscard]] std::vector<std::byte> CrywolfStage(std::uint8_t state, std::uint8_t stage);
// BD 02.
[[nodiscard]] std::vector<std::byte> CrywolfAltars(std::uint32_t light, std::span<const std::uint8_t> altars);
// BD 04.
[[nodiscard]] std::vector<std::byte> CrywolfTimer(std::uint8_t minutes);
// BD 05.
[[nodiscard]] std::vector<std::byte> CrywolfBoss(std::uint32_t life, std::uint8_t count);
// BD 07.
[[nodiscard]] std::vector<std::byte> CrywolfRank(std::uint8_t rank, std::uint32_t experience);
struct Ranked
{
    std::uint8_t place = 0;
    std::string_view name;
    std::uint32_t score = 0;
    std::uint8_t classByte = 0;
};
// BD 08.
[[nodiscard]] std::vector<std::byte> CrywolfRanking(std::span<const Ranked> places);
// BD 03: the result, the altar's value and its key (big-endian).
[[nodiscard]] std::vector<std::byte> CrywolfContractResult(std::uint8_t result, std::uint8_t value, std::uint16_t key);
} // namespace Packets
} // namespace Client::Tests
