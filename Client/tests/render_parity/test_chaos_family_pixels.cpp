#include "Core/PixelSize.h"
#include "support/ChaosFamilyDocuments.h"
#include "support/WindowPixels.h"

#include <gtest/gtest.h>

#include <cstddef>

// The chaos box, the warehouse's keypad and the pet trainer drawn by season1's documents are the ported windows
// (support/WindowPixels.h), at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class ChaosFamilyPixelsTest : public WindowPixelsTest
{
protected:
    // Without one of the two renderers the test is skipped, and no state was drawn.
    template <typename Document> void ExpectEveryStateOn(Core::PixelSize screen)
    {
        const std::size_t drawn = ExpectTheSamePixelsOn<Document>(screen);
        if (!IsSkipped())
        {
            EXPECT_GT(drawn, 0U);
        }
    }
};

TEST_F(ChaosFamilyPixelsTest, TheChaosBoxDocumentDrawsThePortedBoxAt1024x768)
{
    ExpectEveryStateOn<ChaosBoxDocument>(Xga);
}

TEST_F(ChaosFamilyPixelsTest, TheChaosBoxDocumentDrawsThePortedBoxAt1920x1080)
{
    ExpectEveryStateOn<ChaosBoxDocument>(FullHd);
}

TEST_F(ChaosFamilyPixelsTest, TheKeypadDocumentDrawsThePortedKeypadAt1024x768)
{
    ExpectEveryStateOn<KeypadDocument>(Xga);
}

TEST_F(ChaosFamilyPixelsTest, TheKeypadDocumentDrawsThePortedKeypadAt1920x1080)
{
    ExpectEveryStateOn<KeypadDocument>(FullHd);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerDocumentDrawsThePortedMenuAndRecoveryAt1024x768)
{
    ExpectEveryStateOn<TrainerMenuDocument>(Xga);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerDocumentDrawsThePortedMenuAndRecoveryAt1920x1080)
{
    ExpectEveryStateOn<TrainerMenuDocument>(FullHd);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerBoxDocumentDrawsThePortedBoxAt1024x768)
{
    ExpectEveryStateOn<TrainerBoxDocument>(Xga);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerBoxDocumentDrawsThePortedBoxAt1920x1080)
{
    ExpectEveryStateOn<TrainerBoxDocument>(FullHd);
}
} // namespace
} // namespace Client::Tests
