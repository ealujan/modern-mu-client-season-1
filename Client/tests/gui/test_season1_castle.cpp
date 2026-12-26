#include "CastleSiege/CastleWindowView.h"
#include "Core/PixelSize.h"
#include "support/BarArt.h"
#include "support/CastleRig.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

// season1's castle registration and hunting ground windows against the ported drawing (events Task 9): each recorded
// state, drawn by the HUD's turn with the documents' ports, gives the quads the ported drawing gave, with the colors,
// the art and the blends, and leaves the batch as it left it (data/castle/quads.txt and handoff.txt, events Task 6).
namespace
{
using Client::Core::PixelSize;
using Client::Tests::RecordedCase;

using Client::Tests::ShownCastle;
using Client::Tests::ShownCastleViews;
using Client::Tests::ViewsOf;

void ExpectTheStatesOn(PixelSize screen)
{
    const std::filesystem::path data = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "castle";
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(data / "quads.txt");
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::CastleArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<ShownCastle> states = ShownCastleViews(screen);
    ASSERT_GT(states.size(), 20u);
    for (const ShownCastle& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.name, screen.width, screen.height));
        const auto ported = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& one)
                                                 { return one.name == state.name && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        EXPECT_EQ(state.out, ported->handOff);
        Client::Tests::CastleWindowsRig rig(screen);
        ASSERT_NE(rig.windows, nullptr);
        ASSERT_TRUE(rig.Ports().show(state.layer, ViewsOf(state)));
        Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art), ported->vertices);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        ASSERT_FALSE(::testing::Test::HasFailure());
    }
}

TEST(Season1CastleTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn({1024, 768});
}

TEST(Season1CastleTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn({1920, 1080});
}
} // namespace
