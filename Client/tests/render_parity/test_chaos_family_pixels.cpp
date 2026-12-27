#include "Core/PixelSize.h"
#include "support/ChaosFamilyDocuments.h"
#include "support/WindowPixels.h"

#include <gtest/gtest.h>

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
};

TEST_F(ChaosFamilyPixelsTest, TheChaosBoxDocumentDrawsThePortedBoxAt1024x768)
{
    EXPECT_GT(ExpectTheSamePixelsOn<ChaosBoxDocument>(Xga), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheChaosBoxDocumentDrawsThePortedBoxAt1920x1080)
{
    EXPECT_GT(ExpectTheSamePixelsOn<ChaosBoxDocument>(FullHd), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheKeypadDocumentDrawsThePortedKeypadAt1024x768)
{
    EXPECT_GT(ExpectTheSamePixelsOn<KeypadDocument>(Xga), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheKeypadDocumentDrawsThePortedKeypadAt1920x1080)
{
    EXPECT_GT(ExpectTheSamePixelsOn<KeypadDocument>(FullHd), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerDocumentDrawsThePortedMenuAndRecoveryAt1024x768)
{
    EXPECT_GT(ExpectTheSamePixelsOn<TrainerMenuDocument>(Xga), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerDocumentDrawsThePortedMenuAndRecoveryAt1920x1080)
{
    EXPECT_GT(ExpectTheSamePixelsOn<TrainerMenuDocument>(FullHd), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerBoxDocumentDrawsThePortedBoxAt1024x768)
{
    EXPECT_GT(ExpectTheSamePixelsOn<TrainerBoxDocument>(Xga), 0u);
}

TEST_F(ChaosFamilyPixelsTest, TheTrainerBoxDocumentDrawsThePortedBoxAt1920x1080)
{
    EXPECT_GT(ExpectTheSamePixelsOn<TrainerBoxDocument>(FullHd), 0u);
}
} // namespace
} // namespace Client::Tests
