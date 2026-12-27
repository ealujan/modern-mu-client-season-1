#include "Core/PixelSize.h"
#include "Render/TextureSlot.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/SiegeRig.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// The castle battle's controls, skill bar, clock, holders and minimap drawn by season1's documents are the ported ones,
// pixel for pixel: each recorded state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 14;

class SiegePixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "siege", SiegeArtSlots);
        m_painted.emplace(std::string(RecordedMapName), Render::TextureSlot{SiegeMapSlot});
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        const std::vector<ShownSiege> states = ShownSiegeViews(screen);
        ASSERT_GT(states.size(), 100u);
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        for (std::size_t index = GetParam(); index < states.size(); index += Batches)
        {
            const ShownSiege& state = states[index];
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            SCOPED_TRACE(key);
            // A state that the ported piece draws nothing for has no picture to compare.
            const auto ported = m_ported.find(key);
            ASSERT_NE(ported, m_ported.end());
            if (ported->second.vertices.empty())
                continue;
            SiegeRig rig(screen);
            ASSERT_NE(rig.windows, nullptr);
            ExpectTheSameFrames(targets, rig.documents, key, [&] { rig.Show(state.drawn.shown); });
        }
        targets.Close();
    }
};

TEST_P(SiegePixelsTest, TheDocumentsDrawTheSiegePiecesOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn({1024, 768});
}

TEST_P(SiegePixelsTest, TheDocumentsDrawTheSiegePiecesOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn({1920, 1080});
}

INSTANTIATE_TEST_SUITE_P(Batch, SiegePixelsTest, ::testing::Range(std::size_t{0}, Batches));
} // namespace
} // namespace Client::Tests
