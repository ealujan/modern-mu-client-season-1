#include "Core/PixelSize.h"
#include "support/BarArt.h"
#include "support/CharacterScenes.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/QuestDocuments.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <string>
#include <vector>

// The quest window and its button drawn by season1's document are the ported ones, pixel for pixel: each recorded
// state, at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 8;

class QuestPixelsTest : public PortedPixelsTest, public ::testing::WithParamInterface<std::size_t>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        Load(RecordedDataDir() / "quest", QuestArtSlots);
    }

    // The states from `first`, every `step`.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, std::size_t first, std::size_t step)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        const std::vector<FamilyState> states = QuestStates();
        for (std::size_t index = first; index < states.size(); index += step)
        {
            const FamilyState& state = states[index];
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const ScopedInterfaceScale scale(state.interfacePercent);
            QuestWindowsRig windows(screen);
            ASSERT_NE(windows.quests, nullptr);
            CharacterScene scene(m_data);
            const std::string key = std::format("{}x{} {} quest", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, windows.documents, key,
                                [&]
                                {
                                    const auto shown = DrawTheQuestState(scene, state, screen, windows.Ports());
                                    EXPECT_TRUE(shown.HasValue()) << shown.Error();
                                });
        }
        targets.Close();
    }
};

TEST_P(QuestPixelsTest, TheDocumentsDrawTheQuestOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, GetParam(), Batches);
}

TEST_P(QuestPixelsTest, TheDocumentsDrawTheQuestOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, GetParam(), Batches);
}

INSTANTIATE_TEST_SUITE_P(Batch, QuestPixelsTest, ::testing::Range(std::size_t{0}, Batches));
} // namespace
} // namespace Client::Tests
