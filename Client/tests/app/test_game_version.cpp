#include "App/GameVersion.h"

#include <gtest/gtest.h>

// Client::App::LoginVersionOf, the text WinMain's options reader builds for the login's 456 (0x4b91ad..0x4b9271) from
// the file version 0x4aece0 reads.
namespace
{
using Client::App::FileVersion;
using Client::App::LoginVersionOf;
using Client::App::MainExeFileVersion;

// main.exe's VERSIONINFO is 1.2.9.0: "%d.%02d" (0x6c7f88) with the first two, and 'a' (0x6c7f84) plus the third less 1.
TEST(GameVersionTest, TheOriginalsFileVersionReadsItsLetter)
{
    EXPECT_EQ(LoginVersionOf(MainExeFileVersion), "1.02i");
}

// 0x4b91d7..0x4b91da: with the third at 0 there is no letter. The fourth is never read.
TEST(GameVersionTest, WithoutAThirdNumberThereIsNoLetter)
{
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 1, .minor = 2, .build = 0, .revision = 7}), "1.02");
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 10, .minor = 123, .build = 0, .revision = 0}), "10.123");
}

// 0x4b91e7..0x4b9206: up to 26, the letters a to z; above, the byte of the third plus 0x26 and a '+' (0x4b91f4).
TEST(GameVersionTest, TheLetterGoesFromAToZAndThenWithAPlus)
{
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 0, .minor = 97, .build = 1, .revision = 0}), "0.97a");
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 1, .minor = 2, .build = 26, .revision = 0}), "1.02z");
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 1, .minor = 2, .build = 27, .revision = 0}), "1.02A+");
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 1, .minor = 2, .build = 52, .revision = 0}), "1.02Z+");
}

// 0x4b91f4 adds on the low byte alone: a third of 0xda leaves a 0 there, and the strcat of 0x4b9209 adds nothing.
TEST(GameVersionTest, AThirdThatLeavesAZeroByteAddsNothing)
{
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 1, .minor = 2, .build = 0xda, .revision = 0}), "1.02");
    EXPECT_EQ(LoginVersionOf(FileVersion{.major = 1, .minor = 2, .build = 0x1db, .revision = 0}), "1.02\x01+");
}
} // namespace
