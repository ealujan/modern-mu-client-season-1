#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "support/BarArt.h"
#include "support/EventDocuments.h"
#include "support/EventScenes.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <vector>

// season1's Devil Square and Blood Castle windows against the ported drawing (events Task 4): each recorded state,
// drawn by the HUD's turn with the documents' port, gives the quads the ported drawing gave, with the colors, the art
// and the blends (data/events/quads.txt, events Task 2).
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

void ExpectTheStatesOn(Core::PixelSize screen)
{
    const std::vector<Tests::RecordedCase> recorded =
        Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "events" / "quads.txt");
    const Tests::BarArt art(Tests::RepoDataDir(), Tests::EventArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<Tests::EventNpcShown> states = Tests::ShownNpcViews(screen);
    ASSERT_EQ(states.size(), 18u);
    for (const Tests::EventNpcShown& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.state, screen.width, screen.height));
        Tests::EventWindowsRig windows(screen);
        ASSERT_NE(windows.windows, nullptr);
        const Events::EventWindowPorts ports = windows.Ports();
        static_cast<void>(ports.show(state.layer, {.npc = &state.view}));
        const auto ported = std::ranges::find_if(recorded, [&state, screen](const Tests::RecordedCase& one)
                                                 { return one.name == state.state && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Tests::GuiVertices(windows.documents.list, windows.documents.store, art), ported->vertices);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

TEST(Season1EventsTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn(Xga);
}

TEST(Season1EventsTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn(FullHd);
}

// contracts.md names the model, its fields and its zones (the whole file is compared in test_options_panel).
TEST(Season1EventsContractTest, TheContractNamesTheEventWindows)
{
    const std::optional<std::vector<char>> bytes =
        Tests::ReadFileBytes(Tests::RepoDataDir().parent_path() / "Interface" / "contracts.md");
    ASSERT_TRUE(bytes.has_value());
    const std::string text(bytes->begin(), bytes->end());
    const std::size_t section = text.find("## eventos");
    ASSERT_NE(section, std::string::npos);
    for (const char* name :
         {"`title`", "`rows`", "text, columns, kind", "`story`", "- `ventana`", "- `cuadro`", "- `puente`"})
        EXPECT_NE(text.find(name, section), std::string::npos) << name;
}
} // namespace
} // namespace Client::GameGui
