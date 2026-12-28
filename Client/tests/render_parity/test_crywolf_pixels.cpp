#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/CrywolfRig.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// Crywolf's results, notice, defense and contract drawn by season1's documents are the ported ones, pixel for pixel:
// each recorded state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 14;

class CrywolfPixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "notices", {});
        ASSERT_FALSE(HasFatalFailure());
        // The recording names Crywolf's art by its slot.
        m_art.emplace(m_dataRoot, CrywolfArt());
        for (const Data::Textures::TextureSetEntry& entry : CrywolfArt())
            m_painted.emplace(std::format("slot {}", entry.slot), Render::TextureSlot{entry.slot});
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        const std::vector<ShownCrywolf> states = ShownCrywolfViews(screen);
        ASSERT_GT(states.size(), 100u);
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        for (std::size_t index = GetParam(); index < states.size(); index += Batches)
        {
            const ShownCrywolf& state = states[index];
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.recordedAs);
            SCOPED_TRACE(std::format("{} {}", key, state.name));
            // A state that the ported piece draws nothing for has no picture to compare.
            const auto ported = m_ported.find(key);
            ASSERT_NE(ported, m_ported.end());
            if (ported->second.vertices.empty())
            {
                EXPECT_FALSE(state.shown);
                continue;
            }
            CrywolfRig rig(screen);
            ASSERT_NE(rig.windows, nullptr);
            ExpectTheSameFrames(targets, rig.documents, key, [&] { EXPECT_TRUE(Show(rig, state)); });
        }
        targets.Close();
    }
};

TEST_P(CrywolfPixelsTest, TheDocumentsDrawCrywolfAsThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn({1024, 768});
}

TEST_P(CrywolfPixelsTest, TheDocumentsDrawCrywolfAsThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn({1920, 1080});
}

INSTANTIATE_TEST_SUITE_P(Batch, CrywolfPixelsTest, ::testing::Range(std::size_t{0}, Batches));
} // namespace
} // namespace Client::Tests
