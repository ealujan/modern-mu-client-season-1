#include "Core/PixelSize.h"
#include "Render/PackedColor.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/FriendScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The old windows' views (social Task 7): the windows and the bar's icons fill views, and what they draw from them must
// equal the drawing recorded before the split (data/friends/quads.txt and handoff.txt), with the rand(), the DC and
// the controls it leaves (data/friends/after.txt).
namespace
{
using Client::Tests::DrawnVertex;
using Client::Tests::FriendCase;
using Client::Tests::FriendScene;
using Client::Tests::RecordedCase;

std::filesystem::path FriendsData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "friends" / name;
}

constexpr std::string_view QuadsHeader =
    "social Task 7, Step 1: the quads of each state of support/FriendScenes.h (the friends window and its tabs, the\n"
    "add-a-friend box, the message boxes, the chats, the letters, the window list and the bar's friends icons) at\n"
    "1024 x 768 and 1920 x 1080 on the Hud canvas, as the ported drawing at 0d2971ba made them. A window with a\n"
    "portrait is split where the portrait is drawn, each part with the batch's hand-off at its end.";

constexpr std::string_view HandOffHeader =
    "social Task 7, Step 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

constexpr std::string_view AfterHeader =
    "social Task 7, Step 1: per state and size, what the ported drawing at 0d2971ba left besides its quads: the "
    "rand()\n"
    "state after it, the DC's text colors and font, and the old windows' controls (bases, states, scrolls, choices,\n"
    "bars, EDITs with their draw counts and carets, buttons and their presses, the window list's blinks).";

class OldWindowViewsTest : public Client::Tests::GoldenDataTest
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

    // The vertices and the hand-off of `state` on `screen`, split where a portrait is drawn.
    std::vector<RecordedCase> Drawn(const FriendCase& state, Client::Core::PixelSize screen)
    {
        FriendScene scene(m_data, screen);
        state.setUp(scene);
        Client::Tests::DrawTheFriendPiece(scene, state);
        const std::vector<DrawnVertex> all =
            Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                      { return Client::Tests::FriendTextureName(scene.store, slot); });
        std::vector<RecordedCase> parts;
        std::size_t from = 0;
        const std::string name = std::format("{} {}", state.name, Client::Tests::PieceName(state.piece));
        for (const Client::Tests::PortraitCut& cut : scene.cuts)
        {
            const std::size_t to = std::min(cut.vertices, all.size());
            parts.push_back(
                RecordedCase{.name = std::format("{} part {}", name, parts.size()),
                             .screen = screen,
                             .vertices = std::vector<DrawnVertex>(all.begin() + static_cast<std::ptrdiff_t>(from),
                                                                  all.begin() + static_cast<std::ptrdiff_t>(to)),
                             .handOff = cut.handOff});
            from = to;
        }
        parts.push_back(RecordedCase{
            .name = scene.cuts.empty() ? name : std::format("{} part {}", name, parts.size()),
            .screen = screen,
            .vertices = std::vector<DrawnVertex>(all.begin() + static_cast<std::ptrdiff_t>(from), all.end()),
            .handOff = Client::Tests::HandOffOf(scene.sprites)});
        return parts;
    }

    // What the piece leaves besides what it draws.
    std::string AfterOf(const FriendCase& state, Client::Core::PixelSize screen)
    {
        FriendScene scene(m_data, screen);
        state.setUp(scene);
        Client::Tests::DrawTheFriendPiece(scene, state);
        return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} cuts={} |{}", state.name,
                           Client::Tests::PieceName(state.piece), screen.width, screen.height, scene.random.State(),
                           Client::Render::BitsOf(scene.colors.text), Client::Render::BitsOf(scene.colors.background),
                           static_cast<int>(scene.dcFont), scene.cuts.size(), Client::Tests::ControlsOf(scene));
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes draws the quads and leaves the batch as recorded before the split.
TEST_F(OldWindowViewsTest, TheSplitDrawsTheSameWindows)
{
    std::vector<RecordedCase> drawn;
    for (const FriendCase& state : Client::Tests::FriendStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FriendScreens)
        {
            for (RecordedCase& part : Drawn(state, screen))
                drawn.push_back(std::move(part));
        }
    }
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(FriendsData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(FriendsData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(FriendsData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(FriendsData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(FriendsData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// Every state at both sizes leaves the rand(), the DC and the controls as the ported drawing did.
TEST_F(OldWindowViewsTest, TheFillsLeaveTheRandTheDcAndTheControlsAsTheyWere)
{
    std::vector<std::string> lines;
    for (const FriendCase& state : Client::Tests::FriendStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FriendScreens)
            lines.push_back(AfterOf(state, screen));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(FriendsData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}
} // namespace
