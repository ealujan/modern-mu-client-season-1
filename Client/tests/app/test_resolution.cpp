#include "Platform/Resolution.h"

#include "support/AppPrinters.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <iterator>
#include <vector>

// Client::Platform's valid sizes: a common one or a monitor mode (decided 2026-11-03), from 640 × 480 to 1920 × 1080
// (2026-12-10).
namespace
{
using Client::Platform::CappedResolution;
using Client::Platform::CommonResolutions;
using Client::Platform::DescribeValidResolutions;
using Client::Platform::FitsTheMaximum;
using Client::Platform::IsValidResolution;
using Client::Platform::Resolution;
using Client::Platform::ValidResolutions;

TEST(ResolutionTest, TheFiveOfTheOriginalAreCommon)
{
    // The registry's Resolution value, from 0 to 4 (02 § La resolución).
    for (const Resolution resolution : {Resolution{640, 480}, Resolution{800, 600}, Resolution{1024, 768},
                                        Resolution{1280, 1024}, Resolution{1600, 1200}})
    {
        EXPECT_TRUE(std::ranges::binary_search(CommonResolutions, resolution)) << ::testing::PrintToString(resolution);
    }
}

TEST(ResolutionTest, TheCommonOnesUpToTheMaximumAreValidWithoutAMonitor)
{
    for (const Resolution resolution : CommonResolutions)
    {
        EXPECT_EQ(IsValidResolution(resolution, {}), FitsTheMaximum(resolution))
            << ::testing::PrintToString(resolution);
    }
}

TEST(ResolutionTest, AModeOfTheMonitorIsValid)
{
    const std::vector<Resolution> monitor{{1920, 1080}, {1360, 768}};
    EXPECT_TRUE(IsValidResolution({1360, 768}, monitor));
}

TEST(ResolutionTest, ASizeThatIsNeitherIsNotValid)
{
    const std::vector<Resolution> monitor{{1920, 1080}};
    EXPECT_FALSE(IsValidResolution({7, 3}, monitor));
    EXPECT_FALSE(IsValidResolution({1000, 700}, monitor));
    // One's width and another's height make no resolution.
    EXPECT_FALSE(IsValidResolution({1920, 480}, monitor));
    EXPECT_FALSE(IsValidResolution({640, 1080}, monitor));
}

TEST(ResolutionTest, NothingAboveTheMaximumIsValid)
{
    const std::vector<Resolution> monitor{{3840, 2160}, {2560, 1440}, {1920, 1200}};
    for (const Resolution resolution : monitor)
    {
        EXPECT_FALSE(IsValidResolution(resolution, monitor)) << ::testing::PrintToString(resolution);
    }
    EXPECT_FALSE(IsValidResolution({1600, 1200}, monitor));
}

TEST(ResolutionTest, NothingBelowTheReferenceIsValid)
{
    const std::vector<Resolution> monitor{{720, 400}};
    EXPECT_FALSE(IsValidResolution({720, 400}, monitor));
}

TEST(ResolutionTest, TheListGoesFromTheSmallestWithoutRepeats)
{
    // SDL gives a mode per refresh rate and density, from the largest to the smallest.
    const std::vector<Resolution> monitor{{2560, 1440}, {1920, 1080}, {1920, 1080}, {1360, 768}, {720, 400}};
    EXPECT_EQ(DescribeValidResolutions(monitor),
              "640 × 480, 800 × 600, 1024 × 768, 1280 × 720, 1280 × 800, 1280 × 1024, 1360 × 768, 1366 × 768, "
              "1440 × 900, 1600 × 900, 1680 × 1050, 1920 × 1080");
}

TEST(ResolutionTest, WithoutAMonitorTheListIsTheCommonOnesUpToTheMaximum)
{
    std::vector<Resolution> expected;
    std::ranges::copy_if(CommonResolutions, std::back_inserter(expected), FitsTheMaximum);
    EXPECT_EQ(ValidResolutions({}), expected);
}

TEST(ResolutionTest, AboveTheMaximumTheLargestOfTheSameShape)
{
    EXPECT_EQ(CappedResolution({3840, 2160}, {}), (Resolution{1920, 1080}));
    EXPECT_EQ(CappedResolution({2560, 1600}, {}), (Resolution{1680, 1050}));
}

TEST(ResolutionTest, AboveTheMaximumAMonitorModeCounts)
{
    const std::vector<Resolution> monitor{{2560, 1600}, {1728, 1080}};
    EXPECT_EQ(CappedResolution({2560, 1600}, monitor), (Resolution{1728, 1080}));
}

TEST(ResolutionTest, AboveTheMaximumWithoutTheShapeTheClosestOne)
{
    // 21:9 has no size within 1920 × 1080: 16:9 is the closest.
    EXPECT_EQ(CappedResolution({3440, 1440}, {}), (Resolution{1920, 1080}));
}
} // namespace
