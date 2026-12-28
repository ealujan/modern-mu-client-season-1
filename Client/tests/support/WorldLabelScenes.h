#pragma once

#include "Core/PixelSize.h"
#include "Hud/WorldLabelsView.h"
#include "Kernel/WorldState.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/GameData.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/HudNoticeScenes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The labels over the world before they move to documents (over the world Task 1): the queued 3D texts (the 2D pass's
// stage 1), the picked monster's name and the floor items' names (stage 2) and the life bars (the HUD's stage 5), each
// drawn by the game's own functions on a HudScene's world, with a flat projection that places a point where a state
// says. What a state queues goes through the queue's own writer and a floor item arrives as the 20's bytes, read and
// placed by the floor's own pass. Recorded in data/world-labels/.
namespace Client::Tests
{
enum class LabelLayer : std::uint8_t
{
    Texts,
    Names,
    LifeBars,
};

// A recorded state: `twin` names a state it draws the same quads as, `differsFrom` one it must not.
struct LabelState
{
    std::string_view name;
    LabelLayer layer = LabelLayer::Texts;
    std::string_view twin{};
    std::string_view differsFrom{};
};

[[nodiscard]] std::span<const LabelState> LabelStates();

inline constexpr std::array<Core::PixelSize, 2> LabelScreens{{{1024, 768}, {1920, 1080}}};

// What a piece finds in the DC, the measures and the durability flag, and leaves there.
struct LabelGlobals
{
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    Render::Text::TextColors colors{};
    std::int32_t measureWidth = 0;
    std::int32_t measureHeight = 0;
    std::uint8_t durabilityWarning = 0;

    friend bool operator==(const LabelGlobals& left, const LabelGlobals& right)
    {
        return left.font == right.font && left.colors.text == right.colors.text &&
               left.colors.background == right.colors.background && left.measureWidth == right.measureWidth &&
               left.measureHeight == right.measureHeight && left.durabilityWarning == right.durabilityWarning;
    }
};

[[nodiscard]] LabelGlobals GlobalsOf(const Kernel::WorldState& world);
[[nodiscard]] std::string GlobalsText(const LabelGlobals& globals);

// What the frame before leaves to the 2D pass of the next one in the game: the batch of its second cursor, and the DC
// its last writers left. A test reads both from a real frame and holds every state to them.
[[nodiscard]] BatchHandOff BatchAtTheStartOfTheTwoD();
// The measure's height is the screen's.
[[nodiscard]] LabelGlobals GlobalsAtTheStartOfTheTwoD(Core::PixelSize screen);
// The same with the chat log in its window (F4): the frame before ends in the normal font, which the picked monster's
// name draws with.
[[nodiscard]] LabelGlobals GlobalsWithTheLogInItsWindow(Core::PixelSize screen);

struct DrawnLabels
{
    // The layer's quads and the batch after it ("out").
    RecordedCase drawn;
    BatchHandOff in{};
    LabelGlobals inGlobals{};
    LabelGlobals outGlobals{};
    // The rand() of the layer, the queues before and after it, Alt, the targets, the world's width, what stopped the
    // draw, the log's errors and every text asked for, drawn or not, with its font and its bytes in hex.
    std::string after;
    // What the layer's port was shown in the recorded frame, and how many times.
    Hud::WorldTextsView texts;
    Hud::WorldNamesView names;
    Hud::LifeBarsView bars;
    int shows = 0;
};

// Whether the frame has the labels' ports (LabelViewDrawing's, which keep the views) or none.
enum class LabelPorts : std::uint8_t
{
    Kept,
    None,
};

[[nodiscard]] DrawnLabels DrawnLabelState(const LabelState& state, Core::PixelSize screen, const Tables::GameData& data,
                                          LabelPorts ports = LabelPorts::Kept);

// An item on the floor: its code, level and zen, at a cell. `bits` is the skill (0x80), the luck (4) and the option
// (3); `excellent` and `ancient` are the packet's own bytes.
struct DroppedItem
{
    std::uint16_t item = 0;
    std::uint8_t level = 0;
    std::uint32_t zen = 0;
    int x = 0;
    int y = 0;
    std::uint8_t bits = 0;
    std::uint8_t excellent = 0;
    std::uint8_t ancient = 0;
};

// The 20 that brings `items` to the floor's first entries, read by the game's reader, and then the floor's own pass,
// which says which are in view and where on the screen `world.projection` puts them.
void DropFloorItems(HudWorld& world, std::span<const DroppedItem> items);

// What a real game frame (the game scene at `screen` with its documents) hands the labels' pieces.
struct RealFrameSeams
{
    // The batch at the end of a frame (the second cursor's "out") and at the next one's stage 1, with a gate's text
    // queued; and the DC between them.
    BatchHandOff afterTheLastCursor{};
    BatchHandOff atStageOne{};
    LabelGlobals globals{};
    // The batch at the party's bars (the HUD's stage 3) with no name drawn, and with a zen pile's name under Alt.
    BatchHandOff atThePartyWithNoNames{};
    BatchHandOff atThePartyAfterAZenName{};
    // What the zen pile's name went out with.
    BatchHandOff theZenName{};
    // The batch and the DC at the next stage 1 with the chat log in its window.
    BatchHandOff atStageOneWithTheLogInItsWindow{};
    LabelGlobals globalsWithTheLogInItsWindow{};
};

[[nodiscard]] RealFrameSeams ReadTheRealFrames(Core::PixelSize screen);

// The GUI flushes of a game frame from its scene's end on, each as the number of commands it draws with the labels'
// texts (0 for another document's).
struct LabelFlushes
{
    // With a gate's text and a life bar queued and two zen piles of two amounts named under Alt.
    std::vector<std::size_t> withLabels;
    // The frames after, with Alt up and its names off.
    std::vector<std::size_t> without;
    // Of the frame with labels, the place among its flushes of each one with a life bar's quads: the shadow's
    // alpha one and the three additive ones, with no texture.
    std::vector<std::size_t> withABar;
};

[[nodiscard]] LabelFlushes ReadTheLabelFlushes();

// A piece's box on the canvas, in the units of the batch's vertices.
struct CanvasBox
{
    float left = 0.0f;
    float bottom = 0.0f;
    float right = 0.0f;
    float top = 0.0f;
};

// What one game frame draws over the world with a damage number, a gate's text, two zen piles named under Alt and a
// life bar: the place of each among all the frame's GUI flushes, none if it was not drawn, and the boxes of the number,
// the bar and each name.
struct OverTheWorld
{
    std::optional<std::size_t> damage;
    std::optional<std::size_t> texts;
    std::optional<std::size_t> names;
    std::optional<std::size_t> bar;
    CanvasBox damageBox{};
    CanvasBox barBox{};
    std::vector<CanvasBox> nameBoxes;
};

[[nodiscard]] OverTheWorld ReadTheOrderOverTheWorld();

// The press script played on the game scene at 1920 x 1080: each frame's line followed by LabelProbe. Every point on
// an actor or an item is an edge of its pick, searched on a scout scene of the same state.
[[nodiscard]] std::vector<std::string> PlayedLabelScript();
// In Chaos Castle, with Alt's names on: a silent NPC picked hides them. In Lorencia, a silent NPC's bubble and, with
// the chat log in its window, the picked monster's name. Their lines hold the DC's font too.
[[nodiscard]] std::vector<std::string> PlayedCastleScript();
[[nodiscard]] std::vector<std::string> PlayedQuietScript();

// The five targets, Alt's latch and switch, the durability flag and the two queues' counts. The rand() is the frame
// line's.
[[nodiscard]] std::string LabelProbe(const GuiScene& scene);
} // namespace Client::Tests
