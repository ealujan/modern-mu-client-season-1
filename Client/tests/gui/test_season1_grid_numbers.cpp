#include "Gui/GridNumbersWindows.h"

#include "Core/PixelSize.h"
#include "Hud/GridNumbersView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// season1's numbers document against the ported numbers of stage 28 (shop Task 3): shown the view the HUD fills for
// each state of the family's grids and drawn, it gives the quads the ported code gave, with the colors, the art and
// the blends, as recorded before the drawing was deleted (data/shop/grids/quads.txt).
namespace Client::GameGui
{
namespace
{
using Tests::PieceState;
using Tests::RecordedCase;

constexpr std::array<Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path QuadsData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / "grids" / "quads.txt";
}

class Season1GridNumbersTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::InventoryArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(QuadsData()))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

TEST_F(Season1GridNumbersTest, EachStateDrawsAsThePortedNumbers)
{
    std::size_t numbers = 0;
    for (const Core::PixelSize screen : Screens)
    {
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<GridNumbersWindows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        for (const PieceState& state : Tests::GridStates())
        {
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            SCOPED_TRACE(key);
            Tests::ShopScene scene(m_data, screen);
            const Hud::GridNumbersView view = Tests::DrawThePiece(scene, state).numbers;
            numbers += view.numbers.size();
            windows->Show(view, right);
            documents.list.ClearCommands();
            windows->Draw(right, documents.list);
            const auto ported = m_ported.find(key);
            ASSERT_NE(ported, m_ported.end());
            Tests::ExpectTheSameVertices(Tests::GuiVertices(documents.list, documents.store, *m_art),
                                         ported->second.vertices);
        }
        Tests::ExpectNoWarning(documents.sink);
    }
    // The states have numbers: empty views against empty recordings would be equal too.
    EXPECT_GT(numbers, 0u);
}
} // namespace
} // namespace Client::GameGui
