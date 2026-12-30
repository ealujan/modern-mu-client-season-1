#include "Hud/ExperienceNews.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

namespace Client::Hud
{
namespace
{
constexpr ExperienceNews None{};

constexpr ExperienceNews LevelUpFrom(int before)
{
    return {.levelUp = true, .levelBefore = before};
}

TEST(ExperienceNewsTest, EnteringTheWorldIsNoNews)
{
    ExperienceWatch watch;
    EXPECT_EQ(watch.Look(150, 8, 1000), None);
    EXPECT_EQ(watch.Look(150, 8, 1040), None);
}

TEST(ExperienceNewsTest, ALevelUpLastsItsTimeAndEnds)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 9, 1000));
    EXPECT_EQ(watch.Look(151, 0, 1040), LevelUpFrom(150));
    EXPECT_EQ(watch.Look(151, 0, 1040 + ExperienceWatch::LevelUpMs - 1), LevelUpFrom(150));
    EXPECT_EQ(watch.Look(151, 0, 1040 + ExperienceWatch::LevelUpMs), None);
}

TEST(ExperienceNewsTest, ALevelMoreMeanwhileDoesNotStartItAgain)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(1, 0, 0));
    EXPECT_EQ(watch.Look(2, 0, 100), LevelUpFrom(1));
    EXPECT_EQ(watch.Look(5, 0, 2000), LevelUpFrom(1));
    EXPECT_EQ(watch.Look(5, 0, 100 + ExperienceWatch::LevelUpMs), None);
    EXPECT_EQ(watch.Look(6, 0, 200 + ExperienceWatch::LevelUpMs), LevelUpFrom(5));
}

TEST(ExperienceNewsTest, ALevelLessIsNoNews)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(400, 3, 0));
    EXPECT_EQ(watch.Look(1, 9, 40), None);
    EXPECT_EQ(watch.Look(2, 0, 80), LevelUpFrom(1));
}

TEST(ExperienceNewsTest, ADonePartIsTheLastOfThoseThatEndedAndLastsItsTime)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 3, 0));
    EXPECT_EQ(watch.Look(150, 4, 100), (ExperienceNews{.partDone = 3}));
    EXPECT_EQ(watch.Look(150, 7, 200), (ExperienceNews{.partDone = 6}));
    EXPECT_EQ(watch.Look(150, 7, 200 + ExperienceWatch::PartDoneMs - 1), (ExperienceNews{.partDone = 6}));
    EXPECT_EQ(watch.Look(150, 7, 200 + ExperienceWatch::PartDoneMs), None);
}

// The experience can pass the next level's before the server's word of the new level comes.
TEST(ExperienceNewsTest, APartPastTheTenthIsTheTenth)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 9, 0));
    EXPECT_EQ(watch.Look(150, 12, 100), (ExperienceNews{.partDone = 9}));
}

// At the last level the experience goes on past the next one's, and the ring has no more parts to light.
TEST(ExperienceNewsTest, WithTheTenPartsDoneThereIsNoOtherToLight)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(400, 10, 0));
    EXPECT_EQ(watch.Look(400, 11, 100), None);
    EXPECT_EQ(watch.Look(400, 54301, 200), None);
}

TEST(ExperienceNewsTest, ExperienceThatIsLostIsNoNews)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 5, 0));
    EXPECT_EQ(watch.Look(150, 4, 100), None);
    EXPECT_EQ(watch.Look(150, 5, 200), (ExperienceNews{.partDone = 4}));
}

TEST(ExperienceNewsTest, NoPartIsNewsDuringALevelUp)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 8, 0));
    EXPECT_EQ(watch.Look(150, 9, 40), (ExperienceNews{.partDone = 8}));
    EXPECT_EQ(watch.Look(151, 0, 80), LevelUpFrom(150));
    EXPECT_EQ(watch.Look(151, 2, 120), LevelUpFrom(150));
}

TEST(ExperienceNewsTest, WithoutALevelItStartsAnew)
{
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 9, 0));
    EXPECT_EQ(watch.Look(151, 0, 40), LevelUpFrom(150));
    EXPECT_EQ(watch.Look(0, 0, 80), None);
    EXPECT_EQ(watch.Look(400, 5, 120), None);
}

TEST(ExperienceNewsTest, TheClockMayWrap)
{
    constexpr std::uint32_t Last = std::numeric_limits<std::uint32_t>::max();
    ExperienceWatch watch;
    static_cast<void>(watch.Look(150, 9, Last - 200));
    EXPECT_EQ(watch.Look(151, 0, Last - 99), LevelUpFrom(150));
    EXPECT_EQ(watch.Look(151, 0, 1000), LevelUpFrom(150));
    EXPECT_EQ(watch.Look(151, 0, ExperienceWatch::LevelUpMs), None);
}
} // namespace
} // namespace Client::Hud
