#include "CastleSiege/SiegeView.h"
#include "Render/TextureSlot.h"
#include "support/GuiScenes.h"
#include "support/SiegeScenes.h"
#include "support/EventMaps.h"

#include "Core/PixelSize.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Kernel/WorldState.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Session/RuntimeStates.h"
#include "support/FakeTextureStore.h"
#include "support/InventoryScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The castle battle's interface, recorded before anything moves (events Task 11): each piece's quads, hand-offs and
// what it leaves, the real frames' and the presses with what they send.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::BatchHandOff;
using Client::Tests::DrawnVertex;
using Client::Tests::Gesture;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::SiegeDrawn;
using Client::Tests::SiegeScene;
using Client::Tests::SiegeState;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "siege" / name;
}

constexpr std::string_view QuadsHeader = "events Task 11: per state of the castle battle's interface and size, the "
                                         "quads its ported drawing draws (texts are\n"
                                         "quads of the fake letters, named by their pixels) and the batch it leaves.";
constexpr std::string_view HandOffHeader =
    "events Task 11: the batch around each piece. \"out <state>\" is the drawing's exit in the recording's harness.\n"
    "\"before frame <state>\" and \"after frame <state>\" are a real GuiScene frame's, read at the last GUI point or "
    "end\n"
    "of the 2D before the piece's quads and at the first one after them: they are its neighbours'.\n"
    "\"in stage <state>\" and \"out stage <state>\" are the batch at the piece's own stage of a whole HUD, and \"next "
    "stage\"\nthe one when the next piece starts, where something else draws in the stage after it.";
constexpr std::string_view AfterHeader = "events Task 11: per state and size, what the drawing leaves: rand() (for "
                                         "the holders, drawn with the whole HUD,\n"
                                         "the calls they add to it), the clock, the holders' bytes, the DC and each "
                                         "drawn text in hex in draw order, and each with its font.";

// A point of a real frame where the 2D batch can be read: a GUI point, an end of the 2D or of the models, or the
// frame's end.
struct Seen
{
    BatchHandOff handOff{};
    std::vector<DrawnVertex> art;
};

// The quads that are no text: a real frame draws its texts as markers, a piece's harness as the fake letters.
std::vector<DrawnVertex> ArtOf(std::vector<DrawnVertex> vertices)
{
    std::erase_if(vertices, [](const DrawnVertex& vertex) { return vertex.texture.find("text") != std::string::npos; });
    return vertices;
}

// The states drawn in a real frame too.
constexpr std::array<std::string_view, 8> FrameStates{
    "arma-1-elegida-1-con-grupo", "interruptores-los-dos", "interruptores-con-asedio",     "reloj-1h05",
    "arma-1-elegida-1",           "compuerta-cerrada",     "a-mano-skill-bando-1-maestro", "minimapa-2-zoom-1"};

const SiegeState& StateNamed(std::string_view name)
{
    for (const SiegeState& state : Client::Tests::SiegeStates())
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::SiegeStates().front();
}

// Around the scene's own port: which of a real frame's points the documents added, and how many points of the others
// came before the piece's first layer was shown.
class WatchedPorts
{
public:
    WatchedPorts(Client::CastleSiege::CastleSiegeState& castle, std::vector<Client::CastleSiege::SiegeLayer> layers,
                 const std::vector<Seen>& seen)
        : m_castle(castle), m_inner(castle.siegePorts), m_added()
    {
        m_ports.show = [this, &seen, layers = std::move(layers)](Client::CastleSiege::SiegeLayer layer,
                                                                 const Client::CastleSiege::SiegeViews& views)
        {
            const std::size_t from = seen.size();
            if (!layers.empty() && layer == layers.front() && !m_before)
                m_before = from - m_added.size();
            const bool shown = m_inner != nullptr && m_inner->show(layer, views);
            for (std::size_t at = from; at < seen.size(); ++at)
                m_added.push_back(at);
            return shown;
        };
        m_castle.siegePorts = &m_ports;
    }
    ~WatchedPorts()
    {
        m_castle.siegePorts = m_inner;
    }
    WatchedPorts(const WatchedPorts&) = delete;
    WatchedPorts& operator=(const WatchedPorts&) = delete;
    WatchedPorts(WatchedPorts&&) = delete;
    WatchedPorts& operator=(WatchedPorts&&) = delete;

    // The points that were there without the documents.
    [[nodiscard]] std::vector<Seen> Others(const std::vector<Seen>& seen) const
    {
        std::vector<Seen> others;
        for (std::size_t at = 0; at < seen.size(); ++at)
        {
            if (std::ranges::find(m_added, at) == m_added.end())
                others.push_back(seen[at]);
        }
        return others;
    }
    [[nodiscard]] std::optional<std::size_t> Before() const
    {
        return m_before;
    }

private:
    Client::CastleSiege::CastleSiegeState& m_castle;
    const Client::CastleSiege::SiegePorts* m_inner;
    Client::CastleSiege::SiegePorts m_ports;
    std::vector<std::size_t> m_added;
    std::optional<std::size_t> m_before;
};

// The skill's tooltip was asked with the bar's quads already in the batch; the bar is a document's now, so this batch
// has none (test_siege_battle_ui holds that the tooltip comes after the bar). Each played line takes the recorded
// number after its own zero is checked.
void TakeTheRecordedQuadsAtTheTooltip(std::vector<std::string>& after)
{
    constexpr std::string_view None = " quads=0 ";
    const std::vector<std::string> recorded = Client::Tests::ReadLines(DataOf("after.txt"));
    for (std::string& line : after)
    {
        if (line.find(" tooltip=") == std::string::npos)
            continue;
        const std::string state = line.substr(0, line.find(" rand="));
        const auto one = std::ranges::find_if(recorded, [&state](const std::string& each)
                                              { return each.starts_with(state + " rand="); });
        const std::size_t at = line.find(None);
        ASSERT_TRUE(one != recorded.end() && at != std::string::npos) << line;
        const std::size_t from = one->find(" quads=");
        line.replace(at, None.size(), one->substr(from, one->find(' ', from + 1) - from + 1));
    }
}

class SiegeRecordingTest : public SiegeScene
{
protected:
    // One real frame with `name`'s piece: the piece's quads are in it as the harness draws them, one after another, and
    // the batch before and after them is what the frame held.
    void PlayTheFrame(std::string_view name, Client::Core::PixelSize screen, std::vector<RecordedCase>& handOffs)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        ShownOn(screen);
        const SiegeState& state = StateNamed(name);
        const auto open = [this, &state]
        {
            state.open(*this);
            // By hand: a world clock never a second past the last blink, in the frame's clock and in the harness's.
            MutableWorld().States().castleSiege.siegeBattleUi.clock.blinkTime = 1.0e9f;
        };
        open();
        const SiegeDrawn piece = DrawThePiece(state.piece, screen);
        // The piece is its document's: its own batch draws none of it.
        ASSERT_TRUE(ArtOf(piece.vertices).empty()) << name;
        open();
        std::vector<Seen> seen;
        const Client::Tests::FakeTextureStore none;
        const auto look = [this, &seen, &none]
        {
            seen.push_back({.handOff = Client::Tests::HandOffOf(m_target.Sprites()),
                            .art = ArtOf(Client::Tests::VerticesOf(
                                m_target.Sprites(), [&none](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::InventoryTextureName(none, slot); }))});
        };
        const auto gui = m_target.onGui;
        m_target.onGui = [&look, &gui](const Client::Render::GuiDrawList& list)
        {
            look();
            gui(list);
        };
        m_target.onFlush = [&look](const Client::Render::SpriteBatch&) { look(); };
        m_target.onFlushModels = [&look](const Client::Render::SpriteBatch&) { look(); };
        // A document's piece is where its port is asked to show it: the points from there on come after it.
        const WatchedPorts watched(MutableWorld().States().castleSiege, piece.shown.layers, seen);
        Run("real-frame");
        look();
        m_target.onGui = gui;
        m_target.onFlush = nullptr;
        m_target.onFlushModels = nullptr;
        seen = watched.Others(seen);
        const std::optional<std::size_t> before = watched.Before();
        ASSERT_TRUE(before.has_value()) << name << ": the frame does not show the piece";
        ASSERT_GE(*before, 1U) << name;
        ASSERT_LT(*before, seen.size()) << name;
        const auto previous = seen.begin() + static_cast<std::ptrdiff_t>(*before - 1);
        const auto found = seen.begin() + static_cast<std::ptrdiff_t>(*before);
        const std::string label(name);
        handOffs.push_back({.name = "before frame " + label, .screen = screen, .handOff = previous->handOff});
        handOffs.push_back({.name = "after frame " + label, .screen = screen, .handOff = found->handOff});
        // A choice made at this screen's size is in the frame.
        open();
        SCOPED_TRACE(std::string(name));
        EXPECT_EQ(MutableWorld().CastleFlags().siegeActive,
                  name.ends_with("-con-asedio") || name == "reloj-1h05" || name.starts_with("a-mano-skill"))
            << name;
        const Client::Tests::SiegeSeams seams = SeamsOfTheHud(state.piece, screen);
        handOffs.push_back({.name = "in stage " + label, .screen = screen, .handOff = seams.in});
        handOffs.push_back({.name = "out stage " + label, .screen = screen, .handOff = seams.out});
        if (seams.next)
            handOffs.push_back({.name = "next stage " + label, .screen = screen, .handOff = *seams.next});
        // The state's own hand-off is the stage's.
        open();
        EXPECT_EQ(DrawThePiece(state.piece, screen).out, seams.out) << name;
        if (state.piece == Client::Tests::SiegePiece::Controls && state.name.starts_with("arma"))
        {
            open();
            EXPECT_EQ(MutableWorld().States().castleSiege.siegeBattleUi.weaponChoice, 1) << "the click missed";
        }
    }
};

// Every state's quads, hand-off and leftovers are the recorded.
TEST_F(SiegeRecordingTest, TheRecordedBattleIsTodays)
{
    std::vector<RecordedCase> quads;
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
    for (const SiegeState& state : Client::Tests::SiegeStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            state.open(*this);
            ASSERT_FALSE(HasFailure()) << state.name;
            const SiegeDrawn drawn = DrawThePiece(state.piece, screen);
            quads.push_back({.name = state.name, .screen = screen, .vertices = drawn.vertices, .handOff = drawn.out});
            handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawn.out});
            after.push_back(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawn.after));
        }
    }
    for (const std::string_view name : FrameStates)
    {
        for (const Client::Core::PixelSize screen : Screens)
            ASSERT_NO_FATAL_FAILURE(PlayTheFrame(name, screen, handOffs));
    }
    // Every piece's quads are its document's (test_season1_siege):
    // here they draw none.
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    ASSERT_EQ(quads.size(), recorded.size());
    for (std::size_t at = 0; at < recorded.size(); ++at)
    {
        EXPECT_TRUE(quads[at].vertices.empty()) << quads[at].name;
        quads[at].vertices = recorded[at].vertices;
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("handoff.txt"), handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
    ASSERT_NO_FATAL_FAILURE(TakeTheRecordedQuadsAtTheTooltip(after));
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

// The weapon's window and the minimap set no blend: they draw with the one that the recorded frame had at their stage.
TEST_F(SiegeRecordingTest, TheWeaponAndTheMinimapDrawWithTheRecordedBlend)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    std::vector<std::string> blends;
    for (const Client::Core::PixelSize screen : Screens)
    {
        for (const std::string_view name : {"arma-1-elegida-1", "arma-1-elegida-1-con-grupo", "minimapa-2-zoom-1"})
        {
            SCOPED_TRACE(name);
            const auto in =
                std::ranges::find_if(recorded, [name, screen](const RecordedCase& one)
                                     { return one.name == "in stage " + std::string(name) && one.screen == screen; });
            ASSERT_NE(in, recorded.end());
            const SiegeState& state = StateNamed(name);
            state.open(*this);
            const Client::Tests::SiegeSeams seams = SeamsOfTheHud(state.piece, screen);
            const bool weapon = state.piece == Client::Tests::SiegePiece::Controls;
            const std::string& blend = weapon ? seams.shown.weapon.blend : seams.shown.panel.blend;
            EXPECT_EQ(blend, in->handOff.blend == Client::Render::BlendMode::Opaque ? "opaque" : "alpha");
            blends.push_back(blend);
        }
    }
    EXPECT_EQ(blends, (std::vector<std::string>{"opaque", "alpha", "alpha", "opaque", "alpha", "alpha"}));
}

// The minimap's member that no B6 gave a color is white at the panel's alpha.
TEST_F(SiegeRecordingTest, AMemberWithoutAColorIsWhiteAtThePanelsAlpha)
{
    const SiegeState& state = StateNamed("minimapa-2-miembro-sin-color-opacidad-05");
    state.open(*this);
    const SiegeDrawn drawn = DrawThePiece(state.piece, {1024, 768});
    ASSERT_EQ(drawn.shown.panel.members.size(), 1u);
    EXPECT_EQ(drawn.shown.panel.members.front().kind, "miembro-sin-color");
    EXPECT_EQ(drawn.shown.panel.alpha, 0.5f);
}

// Two states look the same only if one says it is the other's twin.
TEST_F(SiegeRecordingTest, EveryStateDiffersFromItsTwin)
{
    std::map<std::string, std::string> looks;
    std::map<std::string, std::string> sameAs;
    // What a document's piece looks like is its recorded quads.
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    for (const SiegeState& state : Client::Tests::SiegeStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            state.open(*this);
            const SiegeDrawn drawn = DrawThePiece(state.piece, screen);
            const auto one = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& each)
                                                  { return each.name == state.name && each.screen == screen; });
            ASSERT_NE(one, recorded.end()) << state.name;
            for (const DrawnVertex& vertex : one->vertices)
                look += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}{}", vertex.bits[0],
                                    vertex.bits[1], vertex.bits[2], vertex.bits[3], vertex.color[0], vertex.color[1],
                                    vertex.color[2], vertex.color[3], vertex.texture, static_cast<int>(vertex.blend));
            look += drawn.after.substr(drawn.after.find(" texts="));
        }
        const std::string key = std::format("{} {}", static_cast<int>(state.piece), state.name);
        EXPECT_TRUE(looks.emplace(state.name, look).second) << "two states named " << key;
        sameAs.emplace(state.name, state.sameAs);
    }
    const auto rootOf = [&sameAs](const std::string& name)
    {
        std::string root = name;
        while (!sameAs.at(root).empty())
            root = sameAs.at(root);
        return root;
    };
    // Pieces that draw nothing look alike: each piece's empty states share one root by name.
    for (auto first = looks.begin(); first != looks.end(); ++first)
    {
        const std::string root = rootOf(first->first);
        EXPECT_EQ(first->second, looks.at(root)) << first->first << " is not " << root;
        for (auto other = std::next(first); other != looks.end(); ++other)
        {
            if (root != rootOf(other->first) && first->second != " texts=-" + std::string(" texts=-"))
            {
                EXPECT_NE(first->second, other->second) << "silent twins: " << first->first << " " << other->first;
            }
        }
    }
}
// ------------------------------------------------------------------------------------------------------------------
// The presses

// A press and what it does: the packets the GameServer gets in its frames and the idle one after them, each by its
// start (none: nothing is sent; the hero's idle action apart), and what the last of those frames holds.
struct Act
{
    ScenePress press{};
    std::vector<std::string> sends{};
    std::string then{};
    // What some frame of the press holds, if the press undoes it when let go.
    std::string during{};
};

struct Stretch
{
    std::string name;
    // The recorded state it starts from.
    std::string_view from;
    std::vector<Act> acts;
};

Act On(Gesture gesture, Canvas canvas, int x, int y, std::string note, std::string then,
       std::vector<std::string> sends = {})
{
    // The .5 lands on its own unit at 2.25 pixels a unit.
    return {.press = {.gesture = gesture,
                      .canvas = canvas,
                      .reference = {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f},
                      .note = std::move(note)},
            .sends = std::move(sends),
            .then = std::move(then)};
}

Act Click(int x, int y, std::string note, std::string then, std::vector<std::string> sends = {})
{
    return On(Gesture::Left, Canvas::Right, x, y, std::move(note), std::move(then), std::move(sends));
}

Act Press(Key key, std::string note, std::string then, std::vector<std::string> sends = {})
{
    return {.press = {.gesture = Gesture::Key, .canvas = Canvas::Right, .key = key, .note = std::move(note)},
            .sends = std::move(sends),
            .then = std::move(then)};
}

// The packets of a frame's line.
std::vector<std::string> SentIn(const std::string& line)
{
    constexpr std::string_view Label = " | sent ";
    std::vector<std::string> packets;
    const std::size_t at = line.find(Label);
    if (at == std::string::npos)
        return packets;
    const std::size_t first = at + Label.size();
    std::string_view rest = std::string_view(line).substr(first, line.find(" | ", first) - first);
    while (!rest.empty())
    {
        const std::size_t space = rest.find(' ');
        const std::string_view word = rest.substr(0, space);
        // A walk (C1 D3) is as long as its path.
        if (word.starts_with("c1") && word.size() > 6 && word.substr(4, 2) == "d3")
            packets.emplace_back("walk");
        else if (word != "-" && !word.starts_with("c10518"))
            packets.emplace_back(word);
        rest.remove_prefix(space == std::string_view::npos ? rest.size() : space + 1);
    }
    return packets;
}

constexpr std::string_view Closes = "c10331";
// The hero's walk: the windows keep the mouse from the world only above y 400, so a press beside the close
// box, under it, walks him.
constexpr std::string_view Walks = "walk";
const std::string_view WeaponShut = "weapon=0,0,261";
const std::string_view GateShut = "gate=0,";

std::vector<Stretch> WeaponScript()
{
    const auto to = [](std::string_view text) { return std::string(text); };
    const std::string close = to(Closes);
    const std::string walks = to(Walks);
    std::vector<Stretch> stretches;
    // Each choice, and the edges of the first one (inclusive: x 470 to 502, y 140 to 172).
    stretches.push_back({.name = "catapulta elecciones",
                         .from = "arma-1",
                         .acts = {Click(486, 139, "above-out", "weapon=1,0,"), Click(486, 140, "top-in", "weapon=1,1,"),
                                  Click(544, 156, "second", "weapon=1,2,"), Click(602, 156, "third", "weapon=1,3,"),
                                  Click(545, 232, "fourth", "weapon=1,4,"), Click(469, 156, "left-out", "weapon=1,4,"),
                                  Click(470, 172, "corner-in", "weapon=1,1,")}});
    stretches.push_back({.name = "trampa elecciones",
                         .from = "arma-2",
                         .acts = {Click(497, 161, "first", "weapon=2,1,"), Click(592, 161, "second", "weapon=2,2,"),
                                  Click(545, 232, "third", "weapon=2,3,")}});
    // The action: nothing without a choice, then C1 B7 01 with the key and the choice, and the close's 31.
    stretches.push_back({.name = "catapulta accion-sin-eleccion",
                         .from = "arma-1",
                         .acts = {Click(545, 350, "action", "weapon=1,0,")}});
    stretches.push_back({.name = "catapulta accion-bordes-de-arriba",
                         .from = "arma-1-elegida-2",
                         .acts = {Click(545, 329, "above-out", "weapon=1,2,"),
                                  Click(545, 330, "top-in", to(WeaponShut), {"c107b701010502", close})}});
    stretches.push_back({.name = "catapulta accion-bordes-de-abajo",
                         .from = "arma-1-elegida-3",
                         .acts = {Click(545, 379, "below-out", "weapon=1,3,"),
                                  Click(545, 378, "bottom-in", to(WeaponShut), {"c107b701010503", close})}});
    stretches.push_back({.name = "catapulta accion-bordes-de-los-lados",
                         .from = "arma-1-elegida-1",
                         .acts = {Click(621, 350, "right-out", "weapon=1,1,"),
                                  Click(620, 350, "right-in", to(WeaponShut), {"c107b701010501", close})}});
    stretches.push_back({.name = "catapulta cerrar",
                         .from = "arma-1-elegida-1",
                         .acts = {Click(494, 407, "close-out", "weapon=1,1,", {walks}),
                                  Click(493, 407, "close-in", to(WeaponShut), {close})}});
    stretches.push_back(
        {.name = "trampa escape", .from = "arma-2", .acts = {Press(Key::Escape, "esc", to(WeaponShut), {close})}});
    return stretches;
}

std::vector<Stretch> WeaponEdgesScript()
{
    const std::string close(Closes);
    const std::string walks(Walks);
    std::vector<Stretch> stretches;
    for (const int mode : {1, 2})
    {
        const int count = mode == 1 ? 3 : 2;
        std::string chosen = std::format("weapon={},0,", mode);
        Stretch stretch{.name = std::format("arma-{} bordes-de-las-elecciones", mode),
                        .from = mode == 1 ? "arma-1" : "arma-2",
                        .acts = {}};
        for (int index = 0; index <= count; ++index)
        {
            const int left = mode == 1 ? 470 + index * 58 : 470 + index * 95;
            const auto edges = index == count ? Client::Tests::EdgesOf(500, 200, 590, 264)
                               : mode == 1    ? Client::Tests::EdgesOf(left, 140, left + 32, 172)
                                              : Client::Tests::EdgesOf(left, 140, left + 54, 182);
            const std::string next = std::format("weapon={},{},", mode, index + 1);
            // Each side's outside point comes before its inside one, so the first pair changes the choice.
            for (std::size_t at = 0; at < edges.size(); ++at)
                stretch.acts.push_back(
                    Click(edges[at].point.x, edges[at].point.y, std::string(edges[at].name), at == 0 ? chosen : next));
            chosen = next;
        }
        stretches.push_back(std::move(stretch));
    }
    stretches.push_back(
        {.name = "trampa accion",
         .from = "arma-2-elegida-1",
         .acts = {Click(469, 350, "left-out", "weapon=2,1,"), Click(545, 329, "above-out", "weapon=2,1,"),
                  Click(545, 350, "action", std::string(WeaponShut), {"c107b701010501", close})}});
    stretches.push_back({.name = "catapulta accion-borde-izquierdo",
                         .from = "arma-1-elegida-1",
                         .acts = {Click(469, 350, "left-out", "weapon=1,1,"),
                                  Click(470, 350, "left-in", std::string(WeaponShut), {"c107b701010501", close})}});
    // The close box, x 470 to 493 and y 395 to 418; below y 399 a press beside it walks the hero.
    stretches.push_back({.name = "catapulta cerrar-izquierda",
                         .from = "arma-1",
                         .acts = {Click(469, 397, "left-out", "weapon=1,0,"),
                                  Click(470, 397, "left-in", std::string(WeaponShut), {close})}});
    stretches.push_back({.name = "catapulta cerrar-arriba",
                         .from = "arma-1",
                         .acts = {Click(480, 394, "above-out", "weapon=1,0,"),
                                  Click(480, 395, "top-in", std::string(WeaponShut), {close})}});
    stretches.push_back({.name = "catapulta cerrar-abajo",
                         .from = "arma-1",
                         .acts = {Click(480, 419, "below-out", "weapon=1,0,", {walks}),
                                  Click(480, 418, "bottom-in", std::string(WeaponShut), {close})}});
    stretches.push_back({.name = "compuerta accion-borde-izquierdo",
                         .from = "compuerta-cerrada",
                         .acts = {Click(470, 350, "left-in", std::string(GateShut), {"c107b201010105", close})}});
    stretches.push_back({.name = "compuerta cerrar-los-lados",
                         .from = "compuerta-cerrada",
                         .acts = {Click(469, 397, "left-out", "gate=1,"), Click(494, 397, "right-out", "gate=1,"),
                                  Click(480, 394, "above-out", "gate=1,"),
                                  Click(470, 397, "left-in", std::string(GateShut), {close})}});
    stretches.push_back({.name = "compuerta cerrar-arriba",
                         .from = "compuerta-cerrada",
                         .acts = {Click(480, 395, "top-in", std::string(GateShut), {close})}});
    return stretches;
}

// The minimap's rows, menu and map at each side. The rows are x 492 to 511, 18 high every 17: two rows share a unit
// and the upper one takes it. The menu's orders are x 511 to 541, 18 high: two share a unit too.
std::vector<Stretch> MinimapEdgesScript()
{
    std::vector<Stretch> stretches;
    const auto chosen = [](int row) { return std::format(" chosen={} ", row); };
    const auto command = [](int order) { return std::format(" command={} ", order); };
    Stretch rows{.name = "minimapa bordes-de-las-filas", .from = "minimapa-2-zoom-1", .acts = {}};
    rows.acts = {Click(501, 307, "above-the-rows", chosen(0)), Click(491, 317, "left-out", chosen(0)),
                 Click(492, 317, "left-in", chosen(1)), Click(511, 334, "right-in", chosen(2)),
                 Click(501, 308, "row-1-top", chosen(1))};
    for (int row = 2; row <= 7; ++row)
    {
        const int top = 308 + 17 * (row - 1);
        rows.acts.push_back(Click(501, top, std::format("row-{}-first-shared", row), chosen(row - 1)));
        rows.acts.push_back(Click(501, top + 1, std::format("row-{}-last-shared", row), chosen(row - 1)));
        rows.acts.push_back(Click(501, top + 2, std::format("row-{}-own", row), chosen(row)));
    }
    rows.acts.push_back(Click(501, 428, "row-7-bottom", chosen(7)));
    rows.acts.push_back(On(Gesture::Right, Canvas::Right, 501, 334, "right", chosen(0)));
    rows.acts.push_back(Click(501, 429, "below-the-rows", chosen(0)));
    stretches.push_back(std::move(rows));
    // Row 2's menu: x 511 to 541, its orders from y 325, 343 and 361.
    const Act row = Click(501, 334, "row", command(3));
    stretches.push_back(
        {.name = "minimapa bordes-del-menu",
         .from = "minimapa-2-zoom-1",
         .acts = {row, Click(542, 334, "right-out", command(3)), Click(526, 324, "above-out", command(3)),
                  Click(526, 380, "below-out", command(3)), Click(526, 325, "top-in", command(0)), row,
                  Click(526, 343, "shared-0-1", command(0)), row, Click(526, 344, "order-1-top", command(1)), row,
                  Click(526, 361, "shared-1-2", command(1)), row, Click(526, 362, "order-2-top", command(2)), row,
                  Click(526, 379, "bottom-in", command(2)), row, Click(541, 334, "right-in", command(0)), row,
                  Click(512, 334, "left-in", command(0))}});
    // The orders of rows 6 and 7, whose menus stand 18 and 36 higher.
    stretches.push_back({.name = "minimapa orden-de-la-fila-6",
                         .from = "minimapa-2-zoom-1",
                         .acts = {Click(501, 402, "row", chosen(6)), Click(526, 384, "order-0", command(0)),
                                  Click(560, 350, "cell", command(3), {"c108b21d069fd200"})}});
    stretches.push_back({.name = "minimapa orden-de-la-fila-7",
                         .from = "minimapa-2-zoom-1",
                         .acts = {Click(501, 419, "row", chosen(7)), Click(526, 419, "order-2", command(2)),
                                  Click(560, 350, "cell", command(3), {"c108b21d079fd202"})}});
    // The map, x 512 to 640 and y 304 to 432: each side's out point sends nothing, and its in point the cell.
    const Act first = Click(501, 317, "row", chosen(1));
    const Act order = Click(526, 335, "order", command(1));
    Stretch map{.name = "minimapa bordes-del-mapa", .from = "minimapa-2-zoom-1", .acts = {}};
    map.acts = {first, order, Click(560, 303, "above-out", command(1)),
                Click(560, 304, "top-in", command(3), {"c108b21d019f0001"}), first, order,
                Click(512, 350, "left-in", command(3), {"c108b21d016fd201"}), first, order,
                Click(640, 350, "right-in", command(3), {"c108b21d01efd201"}), first, order,
                Click(560, 433, "below-out", command(1), {std::string(Walks)}),
                Click(560, 432, "bottom-in", command(3), {"c108b21d01a08001"}), first, order,
                // x 511 is row 3's too, and its menu's: the click chooses both.
                Click(511, 350, "left-out", " chosen=3 ")};
    stretches.push_back(std::move(map));
    return stretches;
}

std::vector<Stretch> GateScript()
{
    const std::string close(Closes);
    const std::string walks(Walks);
    std::vector<Stretch> stretches;
    // The action's box in the step is half open: x 470 to 683 and y 325 to 389.
    stretches.push_back({.name = "compuerta abrir",
                         .from = "compuerta-cerrada",
                         .acts = {Click(545, 324, "above-out", "gate=1,"), Click(545, 389, "below-out", "gate=1,"),
                                  Click(469, 350, "left-out", "gate=1,"),
                                  Click(545, 325, "top-in", std::string(GateShut), {"c107b201010105", close})}});
    stretches.push_back({.name = "compuerta cerrar-la-puerta",
                         .from = "a-mano-compuerta-abierta",
                         .acts = {Click(545, 388, "bottom-in", std::string(GateShut), {"c107b201000105", close})}});
    // x 639 is the last unit of the screen's width: 640 is off it, and no player gets there (pixel 1921 of 1920), but
    // the step takes it.
    stretches.push_back({.name = "compuerta borde-derecho",
                         .from = "compuerta-cerrada",
                         .acts = {Click(639, 350, "x639", std::string(GateShut), {"c107b201010105", close})}});
    stretches.push_back({.name = "compuerta x-640",
                         .from = "compuerta-cerrada",
                         .acts = {Click(640, 350, "x640", std::string(GateShut), {"c107b201010105", close})}});
    stretches.push_back({.name = "compuerta cerrar",
                         .from = "compuerta-cerrada",
                         .acts = {Click(487, 419, "close-out", "gate=1,", {walks}),
                                  Click(487, 418, "close-in", std::string(GateShut), {close})}});
    stretches.push_back({.name = "compuerta escape",
                         .from = "compuerta-cerrada",
                         .acts = {Press(Key::Escape, "esc", std::string(GateShut), {close})}});
    return stretches;
}

Act OnBar(Gesture gesture, int x, int y, std::string note, std::string then, std::vector<std::string> sends = {})
{
    return On(gesture, Canvas::Hud, x, y, std::move(note), std::move(then), std::move(sends));
}

Act Wheel(int x, int y, float notches, std::string note, std::string then)
{
    Act act = OnBar(Gesture::Wheel, x, y, std::move(note), std::move(then));
    act.press.notches = notches;
    return act;
}

std::vector<Stretch> SkillEdgesScript()
{
    const std::string walks(Walks);
    const auto skill = [](int id) { return std::format("skill={},", id); };
    // The arrows, x 43 to 55 and y 4 to 14 (up) and 17 to 28 (down). A step down first, to tell an up from nothing.
    return {{.name = "skill bordes-de-las-flechas",
             .from = "a-mano-skill-bando-1-batalla",
             .acts = {OnBar(Gesture::Left, 49, 20, "down", skill(68)),
                      // The first press beside the arrows walks the hero; after it, the next ones do not.
                      OnBar(Gesture::Left, 42, 8, "up-left-out", skill(68), {walks}),
                      OnBar(Gesture::Left, 56, 8, "up-right-out", skill(68)),
                      OnBar(Gesture::Left, 49, 3, "up-above-out", skill(68)),
                      OnBar(Gesture::Left, 43, 4, "up-corner-in", skill(67)),
                      OnBar(Gesture::Left, 42, 22, "down-left-out", skill(67)),
                      OnBar(Gesture::Left, 49, 16, "down-above-out", skill(67)),
                      OnBar(Gesture::Left, 55, 17, "down-corner-in", skill(68))}}};
}

std::vector<Stretch> SkillScript()
{
    const std::string walks(Walks);
    std::vector<Stretch> stretches;
    // A battle master's list is the skills 67 to 69. The up arrow is x 43 to 56 and y 4 to 15, the down one y 17 to
    // 29, both half open.
    const auto skill = [](int id) { return std::format("skill={},", id); };
    stretches.push_back({.name = "skill flechas",
                         .from = "a-mano-skill-bando-1-batalla",
                         .acts = {OnBar(Gesture::Left, 49, 4, "up-at-first", skill(67)),
                                  OnBar(Gesture::Left, 49, 17, "down", skill(68)),
                                  OnBar(Gesture::Left, 49, 28, "down-bottom-in", skill(69)),
                                  OnBar(Gesture::Left, 43, 22, "down-at-last", skill(69)),
                                  OnBar(Gesture::Left, 55, 14, "up-corner-in", skill(68)),
                                  OnBar(Gesture::Left, 43, 8, "up-left-in", skill(67)),
                                  OnBar(Gesture::Left, 49, 15, "up-below-out", skill(67), {walks}),
                                  // After that walk, the hero walks to neither of these points.
                                  OnBar(Gesture::Left, 56, 22, "down-right-out", skill(67)),
                                  OnBar(Gesture::Left, 49, 29, "down-below-out", skill(67))}});
    stretches.push_back(
        {.name = "skill rueda",
         .from = "a-mano-skill-bando-1-batalla",
         .acts = {Wheel(60, 16, -1.0f, "wheel-down", skill(68)), Wheel(60, 16, 1.0f, "wheel-up", skill(67)),
                  Wheel(60, 16, 1.0f, "wheel-up-at-first", skill(67)),
                  // The wheel changes the skill wherever the mouse is.
                  Wheel(320, 200, -1.0f, "wheel-over-the-world", skill(68))}});
    Act shift{.press = {.gesture = Gesture::Key, .canvas = Canvas::Hud, .key = Key::ShiftLeft, .note = "shift"},
              .then = "skill=70,200,0,255",
              .during = "skill=70,200,5,0"};
    stretches.push_back({.name = "skill shift", .from = "a-mano-skill-bando-1-maestro", .acts = {shift}});
    Act justEnough = shift;
    justEnough.then = "skill=70,";
    justEnough.during = ",5,0";
    stretches.push_back(
        {.name = "skill shift-puntos-justos", .from = "a-mano-skill-puntos-justos", .acts = {justEnough}});
    Act oneShort = shift;
    oneShort.then = ",0,255";
    oneShort.during = {};
    stretches.push_back(
        {.name = "skill shift-puntos-uno-menos", .from = "a-mano-skill-puntos-uno-menos", .acts = {oneShort}});
    shift.then = "skill=70,0,0,255";
    shift.during = {};
    stretches.push_back({.name = "skill shift-sin-puntos", .from = "a-mano-skill-sin-puntos", .acts = {shift}});
    return stretches;
}

// The minimap (test data: the panel at (489, 259); SiegeScenes.cpp says its boxes, all with their edges inside).
std::vector<Stretch> MinimapScript()
{
    std::vector<Stretch> stretches;
    const auto page = [](int value) { return std::format(" page={} ", value); };
    stretches.push_back({.name = "minimapa zoom",
                         .from = "minimapa-0-zoom-1",
                         .acts = {Click(615, 283, "left-out", page(1)), Click(628, 271, "above-out", page(1)),
                                  Click(628, 295, "below-out", page(1)), Click(616, 272, "corner-in", page(2)),
                                  Click(628, 294, "bottom-in", page(1)), Click(639, 283, "right-in", page(2))}});
    const auto alpha = [](std::string_view bits) { return std::format(" alpha={} ", bits); };
    stretches.push_back(
        {.name = "minimapa opacidad",
         .from = "minimapa-0-zoom-1",
         .acts = {Click(493, 295, "left-out", alpha("3f800000")), Click(533, 295, "right-out", alpha("3f800000")),
                  Click(513, 286, "above-out", alpha("3f800000")), Click(513, 304, "below-out", alpha("3f800000")),
                  Click(494, 287, "corner-in", alpha("3f8ccccd")), Click(532, 303, "far-corner-in", alpha("3f000000")),
                  Click(513, 295, "again", alpha("3f19999a")), Click(513, 295, "0.7", alpha("3f333334")),
                  Click(513, 295, "0.8", alpha("3f4cccce")), Click(513, 295, "0.9", alpha("3f666668")),
                  Click(513, 295, "1.0", alpha("3f800001")), Click(513, 295, "second-wrap", alpha("3f000000"))}});
    stretches.push_back(
        {.name = "minimapa tab",
         .from = "minimapa-0-zoom-1",
         .acts = {Press(Key::Tab, "hide", " visible=0 "), Click(628, 283, "zoom-hidden", page(1), {std::string(Walks)}),
                  Press(Key::Tab, "show", " visible=1 ")}});
    // One without guild chooses no row.
    stretches.push_back(
        {.name = "minimapa sin-gremio", .from = "minimapa-0-zoom-1", .acts = {Click(501, 317, "row", " chosen=0 ")}});
    stretches.push_back({.name = "minimapa filas",
                         .from = "minimapa-2-zoom-1",
                         .acts = {Click(501, 317, "row-1", " chosen=1 "), Click(501, 419, "row-7", " chosen=7 "),
                                  Click(492, 308, "corner-in", " chosen=1 "),
                                  On(Gesture::Right, Canvas::Right, 501, 334, "right-on-row", " chosen=0 ")}});
    // An order: the row, its menu and a cell of the map, at both zooms. C1 B2 1D: the row, the cell and the order.
    // With the hero at (175, 205) the crop starts at (111, 0) at zoom 1 and at (0, 0) at zoom 2.
    for (const bool zoomedOut : {false, true})
    {
        stretches.push_back(
            {.name = std::format("minimapa orden zoom-{}", zoomedOut ? 2 : 1),
             .from = zoomedOut ? "minimapa-2-zoom-2" : "minimapa-2-zoom-1",
             .acts = {Click(501, 317, "row", " chosen=1 "), Click(526, 335, "order", " command=1 "),
                      Click(560, 350, "cell", " command=3 ", {zoomedOut ? "c108b21d0160a401" : "c108b21d019fd201"})}});
    }
    stretches.push_back(
        {.name = "minimapa orden-borrada",
         .from = "minimapa-2-orden-0-en-la-mano",
         .acts = {On(Gesture::Right, Canvas::Right, 560, 350, "right-on-map", " chosen=0 ", {"c108b21d02000003"})}});
    stretches.push_back({.name = "minimapa bajo-una-ventana",
                         .from = "minimapa-0-zoom-1",
                         .acts = {Press(Key::V, "inventory", "open=04000000"), Click(628, 283, "zoom", page(1))}});
    return stretches;
}

constexpr std::string_view PressesHeader =
    "events Task 11: each frame of the presses at 1920 x 1080 (test_siege_scenes.cpp): the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, and SiegeProbe.";

class SiegePressesTest : public SiegeScene
{
protected:
    std::vector<std::string> PlayTheAct(const Stretch& stretch, const Act& act)
    {
        const auto probe = [](const Client::Tests::GuiScene& scene) { return Client::Tests::SiegeProbe(scene); };
        std::vector<std::string> lines = Play(act.press, probe);
        // One idle step after each press.
        lines.push_back(FrameLine(act.press.note + " idle", probe));
        std::vector<std::string> sent;
        for (const std::string& line : lines)
        {
            for (std::string& packet : SentIn(line))
                sent.push_back(std::move(packet));
        }
        std::vector<std::string> starts;
        for (std::size_t at = 0; at < sent.size(); ++at)
            starts.push_back(at < act.sends.size() ? sent[at].substr(0, act.sends[at].size()) : sent[at]);
        EXPECT_EQ(starts, act.sends) << stretch.name << " / " << act.press.note;
        EXPECT_NE(lines.back().find(act.then), std::string::npos)
            << stretch.name << " / " << act.press.note << " lacks " << act.then << ": "
            << lines.back().substr(lines.back().rfind(" | open="));
        EXPECT_TRUE(act.during.empty() || std::ranges::any_of(lines, [&act](const std::string& line)
                                                              { return line.find(act.during) != std::string::npos; }))
            << stretch.name << " / " << act.press.note << " never held " << act.during;
        return lines;
    }

    void PlayTheStretches(const std::vector<Stretch>& stretches, std::string_view file)
    {
        std::vector<std::string> played;
        for (const Stretch& stretch : stretches)
        {
            StateNamed(stretch.from).open(*this);
            static_cast<void>(Sent());
            played.push_back("== " + stretch.name);
            for (const Act& act : stretch.acts)
            {
                for (std::string& line : PlayTheAct(stretch, act))
                    played.push_back(std::move(line));
            }
        }
        for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf(file), played, PressesHeader))
            ADD_FAILURE() << differ;
    }
};

TEST_F(SiegePressesTest, TheBattlePressesReplay)
{
    std::vector<Stretch> controls = WeaponScript();
    for (Stretch& stretch : GateScript())
        controls.push_back(std::move(stretch));
    for (Stretch& stretch : WeaponEdgesScript())
        controls.push_back(std::move(stretch));
    PlayTheStretches(controls, "presses-armas.txt");
    std::vector<Stretch> skill = SkillScript();
    for (Stretch& stretch : SkillEdgesScript())
        skill.push_back(std::move(stretch));
    PlayTheStretches(skill, "presses-skill.txt");
    std::vector<Stretch> minimap = MinimapScript();
    for (Stretch& stretch : MinimapEdgesScript())
        minimap.push_back(std::move(stretch));
    PlayTheStretches(minimap, "presses-minimapa.txt");
}
// ------------------------------------------------------------------------------------------------------------------
// The mark outside the table

class SiegeMarkTest : public SiegeScene
{
};

// The commander's seventh row orders with the number 7. The original writes past its table of seven marks and goes on.
TEST_F(SiegeMarkTest, TheSeventhRowsMarkIsIgnoredWithOneLogLine)
{
    StateNamed("minimapa-2-zoom-1").open(*this);
    const std::array<std::uint8_t, 4> seventh{7, 100, 120, 1};
    for (int times = 0; times < 2; ++times)
    {
        Packet(Client::Tests::Packets::Castle(0x1d, seventh));
        EXPECT_FALSE(m_pollFailure.has_value()) << m_pollFailure.value_or("");
    }
    const std::array<std::uint8_t, 4> first{1, 150, 180, 0};
    Packet(Client::Tests::Packets::Castle(0x1d, first));

    EXPECT_FALSE(m_pollFailure.has_value()) << m_pollFailure.value_or("");
    const auto& marks = World().States().castleSiege.siegePanel.status;
    EXPECT_EQ(marks[1], (std::array<std::uint8_t, 5>{1, 150, 180, 0, 100}));
    EXPECT_EQ(std::ranges::count_if(m_sink.lines, [](const std::string& line)
                                    { return line.find("la marca 7") != std::string::npos; }),
              1);
}
} // namespace
