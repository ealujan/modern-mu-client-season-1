#include "CastleSiege/CastleWindowView.h"
#include "Core/PixelSize.h"
#include "support/CastleRig.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// The castle's registration, Senior's and hunting ground windows drawn by season1's documents are the ported ones,
// pixel for pixel: each recorded state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 14;

class CastlePixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "castle", CastleArtSlots);
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        const std::vector<ShownCastle> states = ShownCastleViews(screen);
        ASSERT_GT(states.size(), 20u);
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        for (std::size_t index = GetParam(); index < states.size(); index += Batches)
        {
            const ShownCastle& state = states[index];
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            CastleWindowsRig windows(screen);
            ASSERT_NE(windows.windows, nullptr);
            const CastleSiege::CastlePorts ports = windows.Ports();
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, windows.documents, key,
                                [&] { static_cast<void>(ports.show(state.layer, ViewsOf(state))); });
        }
        targets.Close();
    }
};

TEST_P(CastlePixelsTest, TheDocumentsDrawTheCastleWindowsOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn({1024, 768});
}

TEST_P(CastlePixelsTest, TheDocumentsDrawTheCastleWindowsOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn({1920, 1080});
}

INSTANTIATE_TEST_SUITE_P(Batch, CastlePixelsTest, ::testing::Range(std::size_t{0}, Batches));
} // namespace
} // namespace Client::Tests
