#include "support/NoticeScenes.h"
#include "Core/PixelSize.h"
#include "support/GoldenDir.h"
#include "support/NoticeRig.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// The event notices drawn by season1's documents are the ported ones, pixel for pixel: each recorded state, at both
// sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 14;

class NoticePixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "notices", NoticeArtSlots);
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        const std::vector<ShownNotice> states = ShownNoticeViews(screen);
        ASSERT_GT(states.size(), 100u);
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        for (std::size_t index = GetParam(); index < states.size(); index += Batches)
        {
            const ShownNotice& state = states[index];
            // The recording holds one drawing for each set of twins: a state's is its root's.
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, RootOf(state.name));
            SCOPED_TRACE(std::format("{} as {}", state.name, key));
            const auto ported = m_ported.find(key);
            ASSERT_NE(ported, m_ported.end());
            // A state that the ported piece draws nothing for has no picture to compare.
            if (ported->second.vertices.empty())
                continue;
            NoticeRig rig(screen);
            ASSERT_NE(rig.windows, nullptr);
            ExpectTheSameFrames(targets, rig.documents, key, [&] { rig.Show(state.drawn.shown); });
        }
        targets.Close();
    }
};

TEST_P(NoticePixelsTest, TheDocumentsDrawTheNoticesOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn({1024, 768});
}

TEST_P(NoticePixelsTest, TheDocumentsDrawTheNoticesOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn({1920, 1080});
}

INSTANTIATE_TEST_SUITE_P(Batch, NoticePixelsTest, ::testing::Range(std::size_t{0}, Batches));
} // namespace
} // namespace Client::Tests
