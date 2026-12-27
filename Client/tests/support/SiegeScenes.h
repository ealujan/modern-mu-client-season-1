#pragma once

#include "Audio/SoundId.h"
#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Render/CanvasTransform.h"
#include "Kernel/ActorState.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/Widget.h"
#include "support/EventMaps.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The castle battle's interface (interface step 6, family 8): a game scene on map 30 where each recorded state is
// opened by the server's packets and the game's own openers, each piece's drawing on its own batch, and what a press
// can change (data/siege/).
namespace Client::Tests
{
enum class SiegePiece : std::uint8_t
{
    Holders,
    Clock,
    // The siege weapon's and the gate's windows, stage 18.
    Controls,
    // The battle skill's bar and its help, stage 25.
    Skill,
    // The minimap's panel, stage 31.
    Minimap,
};

// The hero's cell of the scene's entry: inside the switch holders' zone.
inline constexpr std::uint8_t SiegeHomeX = 175;
inline constexpr std::uint8_t SiegeHomeY = 205;

// What a press does not set and the draw reads. The mouse is in the piece's canvas units.
struct SiegeInputs
{
    Ui::Point mouse{};
    float worldClock = 0.0f;
    // The milliseconds from the clock's tick to the draw's.
    std::uint32_t elapsed = 0;
    // The blend the batch enters stage 18 with.
    Render::BlendMode entered = Render::BlendMode::Opaque;
};

// What a piece's turn hands the documents' port: the layers it shows, in order, and their views.
struct HeldSiegeViews
{
    std::vector<CastleSiege::SiegeLayer> layers;
    CastleSiege::SiegeWeaponView weapon;
    CastleSiege::SiegeGateView gate;
    CastleSiege::SiegeSkillView skill;
    CastleSiege::SiegeSkillView help;
    CastleSiege::SiegeClockView clock;
    CastleSiege::SwitchHoldersView holders;
    CastleSiege::SiegePanelView panel;
};

// The views of `held` as the port hands `layer`'s.
[[nodiscard]] CastleSiege::SiegeViews ViewsOf(const HeldSiegeViews& held, CastleSiege::SiegeLayer layer);

// One state's draw: its quads, the batch after it and what it leaves.
struct SiegeDrawn
{
    HeldSiegeViews shown{};
    std::vector<DrawnVertex> vertices;
    BatchHandOff out{};
    std::string after;
};

// The batch at a piece's own stage of a whole HUD: as the stage gets it and as it leaves it. `next` is the batch when
// the next piece starts, where it is not the stage's exit: the weapon's window and the gate's share stage 18 with what
// draws after them.
struct SiegeSeams
{
    BatchHandOff in{};
    BatchHandOff out{};
    std::optional<BatchHandOff> next{};
    // What the HUD's turns showed to the documents.
    HeldSiegeViews shown{};
};

// A point at a side of a box: its last unit inside and its first one outside, in the middle of the other axis.
struct EdgePoint
{
    std::string_view name;
    Ui::Point point{};
    bool inside = false;
};

// The box's eight points, with its last units inside.
[[nodiscard]] std::array<EdgePoint, 8> EdgesOf(int left, int top, int right, int bottom);

namespace Packets
{
// B2 17: the siege on or off; it resets the clock.
[[nodiscard]] std::vector<std::byte> SiegeActive(bool active);
// B2 19: the hero's side, 1 the defender and 2 to 4 the attackers.
[[nodiscard]] std::vector<std::byte> SiegeSide(std::uint8_t side);
// B2 11 with result 1: it opens the gate's window.
[[nodiscard]] std::vector<std::byte> GateOpen(std::uint16_t key);
// B2 1E.
[[nodiscard]] std::vector<std::byte> SiegeTime(std::uint8_t hours, std::uint8_t minutes);
struct SwitchHolderFields
{
    std::uint16_t key = 0x13d;
    std::uint8_t shown = 1;
    std::uint8_t side = 2;
    std::string_view guild = "Teros";
    std::string_view name = "Ceibo";
};
// B2 20: one half of the object of who holds the switches.
[[nodiscard]] std::vector<std::byte> SwitchHolder(const SwitchHolderFields& fields);
} // namespace Packets

class SiegeScene : public GuiScene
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
    // The hero moved to that cell without changing the map (1C with gate 0).
    void Stand(std::uint8_t x, std::uint8_t y)
    {
        Teleport(30, x, y, 0);
    }
    // Skill.bmd's cost of the hero's siege skill.
    [[nodiscard]] std::uint8_t CostOfTheSkill() const;
    // The screen the frames are drawn on, which Click turns its points into pixels by.
    void ShownOn(Core::PixelSize screen)
    {
        m_shown = screen;
    }
    // The stages' seams of the whole HUD as the world stands, from the batch a frame hands to the HUD.
    [[nodiscard]] SiegeSeams SeamsOfTheHud(SiegePiece piece, Core::PixelSize screen);
    // The mouse on a point of the canvas, the left button clicked, and a frame for each.
    void Click(Ui::Point point, Render::Canvas canvas = Render::Canvas::Right);
    // An actor's slot of FillTheField, to take away in Clear.
    void Placed(std::size_t index)
    {
        m_placed.push_back(index);
    }
    // Every piece shut, the hero at home without guild and the clicks, the DC and the inputs at their start.
    void Clear();
    // The piece's drawing on a batch of its own that starts as a frame's.
    [[nodiscard]] SiegeDrawn DrawThePiece(SiegePiece piece, Core::PixelSize screen);
    // The minimap's draw on a batch as it stands, with the right canvas and its blend set here.
    void DrawTheMinimapInto(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Crt::CrtRandom& random,
                            std::optional<Audio::SoundId>& sound);

    SiegeInputs inputs{};

protected:
    std::optional<EntryMap> StartsIn() const override
    {
        return EntryMap{.map = 30, .x = SiegeHomeX, .y = SiegeHomeY};
    }
    bool HidesTheSiegePanel() const override
    {
        return false;
    }
    void TheWorld() override;

private:
    Core::PixelSize m_shown{1920, 1080};
    Ui::GameUiState m_savedUi{};
    Kernel::MouseState m_savedMouse{};
    Kernel::HudState m_savedHud{};
    Kernel::ActorState m_savedHero{};
    Kernel::GuildDirectory m_savedGuild{};
    std::array<std::uint8_t, 9> m_savedSkills{};
    std::uint8_t m_savedSkillCount = 0;
    std::vector<std::size_t> m_placed;
};

struct SiegeState
{
    std::string name;
    SiegePiece piece = SiegePiece::Holders;
    std::function<void(SiegeScene&)> open;
    // The state it must equal, if the code cannot tell them apart.
    std::string sameAs{};
};

[[nodiscard]] std::span<const SiegeState> SiegeStates();

// `actors` live actors in the pool's slots, set by hand (the viewport's packets would load their models, and no frame
// can draw them): kinds 1, 2 and 4 in turn, every other one of the side of B2 19's 2, one NPC of kind 2 in every
// seven, spread over the map. SiegeScene::Clear takes them away.
void FillTheField(SiegeScene& scene, int actors, bool everyOneAnEnemy = false);

// The panel, the controls' state, the holders, the hero's skill, the clicks, the DC.
[[nodiscard]] std::string SiegeProbe(const GuiScene& scene);
} // namespace Client::Tests
