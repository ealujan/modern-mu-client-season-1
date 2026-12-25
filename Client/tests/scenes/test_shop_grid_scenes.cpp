#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/PanelRegistry.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The grids of the shop family's windows, recorded before anything moves (shop Task 1): the numbers' quads and what
// they leave (stage 28), the 3D items' places (stage 27), and the presses on each grid with what they send.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::BatchHandOff;
using Client::Tests::Gesture;
using Client::Tests::GridPlace;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::ShopGrid;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / "grids" / name;
}

constexpr std::string_view QuadsHeader =
    "shop Task 1: per grid state and size, the quads the ported numbers of stage 28 draw (the inventory's own go to\n"
    "its document; after.txt has the counts it is given) and the batch they leave.";
constexpr std::string_view HandOffHeader =
    "shop Task 1: the batch at stage 28. \"in <state>\" and \"out <state>\" are the drawing's entry and exit in the\n"
    "recording's scene; \"in frame <window>\" and \"out frame <window>\" the ones of a real GuiScene frame: the batch\n"
    "when the inventory's numbers document draws at stage 28 (the inventory holds a sword, which has no number, so\n"
    "nothing has changed the color yet) and when the next GUI point of the frame draws.";
constexpr std::string_view AfterHeader =
    "shop Task 1: per grid state and size, what stage 28 leaves: rand(), the DC's colors, font and last measure, the\n"
    "corners, the mouse, mixPrice, the texts in hex and what the inventory's numbers view holds.";
constexpr std::string_view ItemsHeader =
    "shop Task 1: per grid state and size, the origins of the 3D triangles of stage 27, as bits, and the rand() and\n"
    "the item angles after them.";

bool IsAFrameSeam(const RecordedCase& recorded)
{
    return recorded.name.starts_with("in frame ") || recorded.name.starts_with("out frame ");
}

// The cases of handoff.txt of one kind (the states' or the real frames'), so that each test writes its own.
std::vector<RecordedCase> HandOffsOfKind(bool frames)
{
    const std::filesystem::path path = DataOf("handoff.txt");
    std::vector<RecordedCase> kept;
    if (!std::filesystem::exists(path))
        return kept;
    for (RecordedCase& recorded : Client::Tests::ReadRecordedCases(path))
    {
        if (IsAFrameSeam(recorded) == frames)
            kept.push_back(std::move(recorded));
    }
    return kept;
}

void CheckTheHandOffs(const std::vector<RecordedCase>& played, bool frames)
{
    if (Client::Tests::RecordingGuiData())
    {
        std::vector<RecordedCase> all = frames ? HandOffsOfKind(false) : played;
        const std::vector<RecordedCase> others = frames ? played : HandOffsOfKind(true);
        all.insert(all.end(), others.begin(), others.end());
        Client::Tests::WriteRecordedCases(DataOf("handoff.txt"), all, HandOffHeader);
        Client::Tests::FailBecauseRecorded(DataOf("handoff.txt"));
        return;
    }
    const std::vector<RecordedCase> recorded = HandOffsOfKind(frames);
    ASSERT_EQ(recorded.size(), played.size());
    for (std::size_t line = 0; line < recorded.size(); ++line)
    {
        EXPECT_EQ(recorded[line].name, played[line].name);
        EXPECT_EQ(recorded[line].handOff, played[line].handOff) << recorded[line].name;
    }
}

struct Played
{
    std::vector<RecordedCase> quads;
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
};

class ShopGridRecordingTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    Played PlayTheStates()
    {
        Played played;
        for (const PieceState& state : Client::Tests::GridStates())
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                ShopScene scene(m_data, screen);
                PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
                played.quads.push_back(
                    {.name = state.name, .screen = screen, .vertices = drawing.vertices, .handOff = drawing.out});
                played.handOffs.push_back({.name = "in " + state.name, .screen = screen, .handOff = drawing.in});
                played.handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawing.out});
                played.after.push_back(
                    std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
            }
        }
        return played;
    }

    std::vector<std::string> ItemsOf(const PieceState& state, Client::Core::PixelSize screen)
    {
        ShopScene scene(m_data, screen);
        return Client::Tests::ItemsOfTheGrids(scene, state);
    }

    Client::Tables::GameData m_data;
};

// Stage 28 draws every state's numbers as recorded, and leaves the batch, the rand() and the DC as recorded.
TEST_F(ShopGridRecordingTest, TheGridsNumbersAreTheRecorded)
{
    const Played played = PlayTheStates();
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("quads.txt"), played.quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), played.after, AfterHeader))
        ADD_FAILURE() << differ;
    CheckTheHandOffs(played.handOffs, false);
}

// Stage 27 puts every state's 3D items where they stood.
TEST_F(ShopGridRecordingTest, TheGridsItemsStandWhereTheyStood)
{
    std::vector<std::string> lines;
    for (const PieceState& state : Client::Tests::GridStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            for (std::string& line : ItemsOf(state, screen))
                lines.push_back(std::move(line));
        }
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("items.txt"), lines, ItemsHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states draw the same numbers and items only if one says it is the other's twin.
TEST_F(ShopGridRecordingTest, EveryStateDiffersFromItsTwin)
{
    std::map<std::string, std::string> looks;
    std::map<std::string, std::string> sameAs;
    for (const PieceState& state : Client::Tests::GridStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            ShopScene scene(m_data, screen);
            const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
            for (const Client::Tests::DrawnVertex& vertex : drawing.vertices)
                look += std::format("{:08x}{:08x}{:08x}{}", vertex.bits[0], vertex.bits[1], vertex.color[1],
                                    vertex.texture);
            std::vector<std::string> items = ItemsOf(state, screen);
            for (std::size_t line = 1; line < items.size(); ++line)
                look += items[line];
        }
        EXPECT_TRUE(looks.emplace(state.name, look).second) << "two states named " << state.name;
        sameAs.emplace(state.name, state.sameAs);
    }
    for (auto first = looks.begin(); first != looks.end(); ++first)
    {
        const std::string& declared = sameAs.at(first->first);
        if (!declared.empty())
        {
            EXPECT_EQ(first->second, looks.at(declared)) << first->first << " is not " << declared;
        }
        for (auto other = std::next(first); other != looks.end(); ++other)
        {
            const auto rootOf = [&sameAs](const std::string& name)
            { return sameAs.at(name).empty() ? name : sameAs.at(name); };
            if (rootOf(first->first) != rootOf(other->first))
            {
                EXPECT_NE(first->second, other->second) << "silent twins: " << first->first << " " << other->first;
            }
        }
    }
}

class ShopFrameTest : public Client::Tests::ShopGuiScene
{
protected:
    // The batch at stage 28 and at the next GUI point, in a frame with `piece`'s window and, in the inventory, a
    // sword: an item with no number, so that the frame has its 3D pass and the numbers leave the color as it was.
    void TheSeamsOf(ShopPiece piece, std::string_view name, std::vector<RecordedCase>& seams)
    {
        m_world->Panels() = Client::Ui::PanelState{};
        OpenByPacket(piece);
        m_world->Dialogs().current = 0;
        Client::Tests::PutInventoryItem(*m_world, 0, 0x0001, 1, 2, 20);
        Run("opened");
        const std::size_t points = m_guiPoints.size();
        Run("real-frame");
        const std::size_t numbers = TheNumbersPointFrom(points);
        ASSERT_LT(numbers + 1, m_guiPoints.size()) << name;
        seams.push_back(
            {.name = std::format("in frame {}", name), .screen = Screen(), .handOff = m_guiPoints[numbers].handOff});
        seams.push_back({.name = std::format("out frame {}", name),
                         .screen = Screen(),
                         .handOff = m_guiPoints[numbers + 1].handOff});
    }

    // The frame's GUI point of the inventory's numbers: the first after its 3D items' pass.
    [[nodiscard]] std::size_t TheNumbersPointFrom(std::size_t first) const
    {
        const std::size_t frame = m_target.frames.size() - 1;
        const auto& events = m_target.frames[frame].events;
        std::size_t at = 0;
        for (std::size_t event = 0; event < events.size(); ++event)
        {
            if (events[event].kind == Client::Tests::FrameEvent::Kind::Models && !events[event].modelVertices.empty())
                at = event;
        }
        for (std::size_t point = first; point < m_guiPoints.size(); ++point)
        {
            if (m_guiPoints[point].frame == frame && m_guiPoints[point].events > at)
                return point;
        }
        return m_guiPoints.size();
    }
};

// Lessons 3 and 17: each recorded state enters stage 28 as a real frame does, and the real frames hand over what
// handoff.txt says.
TEST_F(ShopFrameTest, TheHandOffsAreARealFrames)
{
    std::vector<RecordedCase> seams;
    ASSERT_NO_FATAL_FAILURE(TheSeamsOf(ShopPiece::Shop, "shop", seams));
    ASSERT_NO_FATAL_FAILURE(TheSeamsOf(ShopPiece::Vault, "vault", seams));
    ASSERT_NO_FATAL_FAILURE(TheSeamsOf(ShopPiece::ChaosBox, "chaos-box", seams));
    ASSERT_NO_FATAL_FAILURE(TheSeamsOf(ShopPiece::Trade, "trade", seams));
    ASSERT_NO_FATAL_FAILURE(TheSeamsOf(ShopPiece::PersonalShop, "other-shop", seams));
    CheckTheHandOffs(seams, true);
    ShopScene scene(*m_data, Screen());
    const BatchHandOff entry = Client::Tests::HandOffOf(scene.sprites);
    for (const RecordedCase& seam : seams)
    {
        if (seam.name.starts_with("in "))
        {
            EXPECT_EQ(seam.handOff, entry) << seam.name << ": the states do not start as a frame does";
        }
    }
}
} // namespace
