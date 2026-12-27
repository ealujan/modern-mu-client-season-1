#include "Core/PixelSize.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"
#include "support/SiegeRig.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <vector>

// season1's castle battle documents against the ported drawing (events Task 14): each recorded state of the controls,
// the skill bar, the clock and the holders gives the quads the ported drawing gave, with the colors, the art and the
// blends, and leaves the batch as it left it (data/siege/quads.txt, events Task 11).
namespace
{
using Client::Core::PixelSize;
using Client::Tests::RecordedCase;
using Client::Tests::ShownSiege;

void ExpectTheStatesOn(PixelSize screen)
{
    const std::filesystem::path data = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "siege";
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(data / "quads.txt");
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::SiegeArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<ShownSiege> states = Client::Tests::ShownSiegeViews(screen);
    ASSERT_GT(states.size(), 100u);
    Client::Tests::SiegeRig rig(screen);
    ASSERT_NE(rig.windows, nullptr);
    for (const ShownSiege& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.name, screen.width, screen.height));
        const auto ported = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& one)
                                                 { return one.name == state.name && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        EXPECT_EQ(state.drawn.out, ported->handOff);
        rig.documents.list.ClearCommands();
        rig.Show(state.drawn.shown);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art), ported->vertices);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        ASSERT_FALSE(::testing::Test::HasFailure());
    }
}

TEST(Season1SiegeTest, EachStateDrawsAsThePortedPieceAt1024x768)
{
    ExpectTheStatesOn({1024, 768});
}

TEST(Season1SiegeTest, EachStateDrawsAsThePortedPieceAt1920x1080)
{
    ExpectTheStatesOn({1920, 1080});
}
} // namespace
