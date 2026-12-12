#include "Render/InterfaceScale.h"

#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

// The player's interface scale (MuMain's UIScalePercent): 75 to 150 %, 100 until the configuration sets it.
namespace
{
using namespace Client::Render;
using Client::Tests::ScopedInterfaceScale;

TEST(InterfaceScale, TakesSeventyFiveToOneHundredFiftyPercent)
{
    EXPECT_FALSE(IsValidInterfaceScale(74));
    EXPECT_TRUE(IsValidInterfaceScale(75));
    EXPECT_TRUE(IsValidInterfaceScale(150));
    EXPECT_FALSE(IsValidInterfaceScale(151));
}

TEST(InterfaceScale, IsOneHundredPercentUntilSet)
{
    EXPECT_EQ(InterfaceScalePercent(), DefaultInterfaceScalePercent);
    EXPECT_EQ(DefaultInterfaceScalePercent, 100);
}

TEST(InterfaceScale, KeepsASetValueInsideTheRange)
{
    const ScopedInterfaceScale scope(100);
    SetInterfaceScalePercent(200);
    EXPECT_EQ(InterfaceScalePercent(), 150);
    SetInterfaceScalePercent(10);
    EXPECT_EQ(InterfaceScalePercent(), 75);
}

TEST(InterfaceScale, AScopeGivesThePreviousValueBack)
{
    {
        const ScopedInterfaceScale outer(90);
        {
            const ScopedInterfaceScale inner(130);
            EXPECT_EQ(InterfaceScalePercent(), 130);
        }
        EXPECT_EQ(InterfaceScalePercent(), 90);
    }
    EXPECT_EQ(InterfaceScalePercent(), 100);
}
} // namespace
