#include "Render/TextureSlot.h"
#include "support/SiegeScenes.h"

#include "Core/PixelSize.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Kernel/WorldState.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Session/RuntimeStates.h"
#include "support/FakeTextureStore.h"
#include "support/InventoryScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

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
#include <vector>

// The castle battle's interface, recorded before anything moves (events Task 11): each piece's quads, hand-offs and
// what it leaves, the real frames' and the presses with what they send.
namespace
{
using Client::Tests::BatchHandOff;
using Client::Tests::DrawnVertex;
using Client::Tests::RecordedCase;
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
    "of the 2D before the piece's quads and at the first one after them.";
constexpr std::string_view AfterHeader = "events Task 11: per state and size, what the drawing leaves: rand() (0 for "
                                         "the holders, drawn with the whole HUD),\n"
                                         "the clock, the holders' bytes, the DC and each drawn text in hex.";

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
constexpr std::array<std::string_view, 2> FrameStates{"interruptores-los-dos", "reloj-1h05"};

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

class SiegeRecordingTest : public SiegeScene
{
protected:
    // One real frame with `name`'s piece: the piece's quads are in it as the harness draws them, one after another, and
    // the batch before and after them is what the frame held.
    void PlayTheFrame(std::string_view name, Client::Core::PixelSize screen, std::vector<RecordedCase>& handOffs)
    {
        m_target.SetScreen(screen);
        m_gui->Resize(screen);
        const SiegeState& state = StateNamed(name);
        const auto open = [this, &state]
        {
            state.open(*this);
            // By hand: a world clock never a second past the last blink, in the frame's clock and in the harness's.
            MutableWorld().States().castleSiege.siegeBattleUi.clock.blinkTime = 1.0e9f;
        };
        open();
        const std::vector<DrawnVertex> own = ArtOf(DrawThePiece(state.piece, screen).vertices);
        ASSERT_FALSE(own.empty()) << name;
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
        Run("real-frame");
        look();
        m_target.onGui = gui;
        m_target.onFlush = nullptr;
        m_target.onFlushModels = nullptr;
        const auto holds = [&own](const Seen& point)
        { return std::ranges::search(point.art, own).begin() != point.art.end(); };
        const auto found = std::ranges::find_if(seen, holds);
        ASSERT_NE(found, seen.end()) << name << ": the frame does not draw the piece as the harness does";
        ASSERT_NE(found, seen.begin()) << name;
        const std::string label(name);
        handOffs.push_back({.name = "before frame " + label, .screen = screen, .handOff = std::prev(found)->handOff});
        handOffs.push_back({.name = "after frame " + label, .screen = screen, .handOff = found->handOff});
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
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("handoff.txt"), handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Two states look the same only if one says it is the other's twin.
TEST_F(SiegeRecordingTest, EveryStateDiffersFromItsTwin)
{
    std::map<std::string, std::string> looks;
    std::map<std::string, std::string> sameAs;
    for (const SiegeState& state : Client::Tests::SiegeStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            state.open(*this);
            const SiegeDrawn drawn = DrawThePiece(state.piece, screen);
            for (const DrawnVertex& vertex : drawn.vertices)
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
} // namespace
