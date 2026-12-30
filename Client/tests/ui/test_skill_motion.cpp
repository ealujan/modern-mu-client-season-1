#include "Hud/SkillMotion.h"

#include "Hud/BarView.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace Client::Hud
{
namespace
{
constexpr std::uint32_t Frame = 10;
constexpr int Skills = 5;
constexpr float CellWidth = 32.0f;
constexpr float ListLeft = 200.0f;
constexpr float ListTop = 388.0f;

BarSkill SkillAt(int slot)
{
    BarSkill skill;
    skill.art = std::string(SkillArt);
    skill.cell = 10 + slot;
    skill.slot = slot;
    return skill;
}

float LeftOf(int slot)
{
    return ListLeft + CellWidth * static_cast<float>(slot);
}

// A bar looked at every frame, as the game does, whose document puts the five skills of its list in a row.
class SkillMotionTest : public testing::Test
{
protected:
    explicit SkillMotionTest(std::uint32_t start = 5000)
    {
        m_view.clock = start;
        m_view.skillShown = true;
        Hold(1);
    }

    void Hold(int slot)
    {
        m_view.skill = SkillAt(slot);
        for (BarSkill& skill : m_view.skillList)
            skill.chosen = skill.slot == slot;
    }

    void Open()
    {
        m_view.skillListOpen = true;
        for (int slot = 0; slot < Skills; ++slot)
        {
            m_view.skillList.push_back(SkillAt(slot));
            m_view.skillList.back().chosen = slot == m_view.skill.slot;
        }
    }

    // As the view is from the moment that the list closes.
    void Close()
    {
        m_view.skillListOpen = false;
        m_view.skillList.clear();
        m_pointed = -1;
    }

    // A click on that skill of the list.
    void Choose(int slot)
    {
        Close();
        Hold(slot);
    }

    SkillMotion Look()
    {
        std::vector<SkillPlace> places;
        for (const BarSkill& skill : m_view.skillList)
            places.push_back({.slot = skill.slot,
                              .left = LeftOf(skill.slot) + m_moved,
                              .top = ListTop,
                              .pointed = skill.slot == m_pointed});
        return m_watch.Look(m_view, places);
    }

    SkillMotion After(std::uint32_t ms)
    {
        for (std::uint32_t gone = Frame; gone < ms; gone += Frame)
        {
            m_view.clock += Frame;
            static_cast<void>(Look());
        }
        m_view.clock += ms % Frame == 0 ? Frame : ms % Frame;
        return Look();
    }

    static void ExpectNoChange(const SkillMotion& motion)
    {
        EXPECT_EQ(motion.before.art, "");
        EXPECT_FLOAT_EQ(motion.belt, 1.0f);
        EXPECT_FLOAT_EQ(motion.changeSeconds, -1.0f);
    }

    static void ExpectNoList(const SkillMotion& motion)
    {
        EXPECT_FALSE(motion.listShown);
        EXPECT_TRUE(motion.list.empty());
        EXPECT_EQ(motion.pointed, -1);
        EXPECT_FALSE(motion.markShown);
    }

    BarView m_view;
    SkillWatch m_watch;
    int m_pointed = -1;
    float m_moved = 0.0f;
};

class SkillMotionAcrossTheClockTest : public SkillMotionTest
{
protected:
    SkillMotionAcrossTheClockTest() : SkillMotionTest(std::numeric_limits<std::uint32_t>::max() - 150) {}
};

TEST_F(SkillMotionTest, TheFirstSkillIsNoChange)
{
    const SkillMotion motion = Look();
    ExpectNoChange(motion);
    ExpectNoList(motion);
}

TEST_F(SkillMotionTest, ASkillAfterNoneIsNoChange)
{
    m_view.skill = {};
    static_cast<void>(Look());
    Hold(2);
    ExpectNoChange(After(Frame));

    m_view.skillShown = false;
    static_cast<void>(After(Frame));
    m_view.skillShown = true;
    Hold(3);
    ExpectNoChange(After(Frame));
}

TEST_F(SkillMotionTest, ABarThatWasNotSeenComesBackSettled)
{
    static_cast<void>(Look());
    Hold(3);
    m_view.clock += SkillWatch::UnseenMs + 1;
    ExpectNoChange(Look());
}

TEST_F(SkillMotionTest, ALaterSkillComesFromTheRight)
{
    static_cast<void>(Look());
    Hold(3);
    const SkillMotion start = After(Frame);
    EXPECT_EQ(start.before.slot, 1);
    EXPECT_EQ(start.side, 1);
    EXPECT_FLOAT_EQ(start.belt, 0.0f);
    EXPECT_FLOAT_EQ(start.changeSeconds, 0.0f);

    const SkillMotion middle = After(150);
    EXPECT_NEAR(middle.belt, 0.52f, 0.03f);
    EXPECT_NEAR(middle.changeSeconds, 0.15f, 0.001f);
    EXPECT_NEAR(After(150).belt, 1.06f, 0.005f);

    const SkillMotion end = After(120);
    EXPECT_EQ(end.before.art, "");
    EXPECT_FLOAT_EQ(end.belt, 1.0f);
    EXPECT_NEAR(end.changeSeconds, 0.42f, 0.001f);
    ExpectNoChange(After(SkillWatch::ChangedMs - SkillWatch::BeltMs));
}

TEST_F(SkillMotionTest, AnEarlierSkillComesFromTheLeft)
{
    static_cast<void>(Look());
    Hold(0);
    EXPECT_EQ(After(Frame).side, -1);
}

TEST_F(SkillMotionTest, TheSameIconInAnotherPlaceIsNoChange)
{
    static_cast<void>(Look());
    m_view.skill.slot = 4;
    m_view.skill.number = 2;
    m_view.skill.unusable = true;
    ExpectNoChange(After(Frame));
}

TEST_F(SkillMotionTest, AChangeHalfwayStartsAgainFromTheOneThatWasComing)
{
    static_cast<void>(Look());
    Hold(3);
    static_cast<void>(After(200));
    Hold(2);
    const SkillMotion motion = After(Frame);
    EXPECT_EQ(motion.before.slot, 3);
    EXPECT_EQ(motion.side, -1);
    EXPECT_FLOAT_EQ(motion.belt, 0.0f);
    EXPECT_FLOAT_EQ(motion.changeSeconds, 0.0f);
}

TEST_F(SkillMotionTest, TheListRisesAndThenItsCellsSpread)
{
    static_cast<void>(Look());
    Open();
    const SkillMotion start = After(Frame);
    EXPECT_TRUE(start.listShown);
    EXPECT_EQ(start.list.size(), 5u);
    EXPECT_FLOAT_EQ(start.rise, 0.0f);
    EXPECT_FLOAT_EQ(start.spread, 0.0f);

    const SkillMotion rising = After(70);
    EXPECT_GT(rising.rise, 0.7f);
    EXPECT_LT(rising.rise, 1.0f);
    EXPECT_FLOAT_EQ(rising.spread, 0.0f);

    const SkillMotion spreading = After(90);
    EXPECT_FLOAT_EQ(spreading.rise, 1.0f);
    EXPECT_GT(spreading.spread, 0.4f);

    float most = 0.0f;
    for (int frame = 0; frame < 20; ++frame)
        most = std::max(most, After(Frame).spread);
    EXPECT_GT(most, 1.0f);
    EXPECT_LT(most, 1.05f);
    EXPECT_FLOAT_EQ(After(Frame).spread, 1.0f);
}

TEST_F(SkillMotionTest, AListThatWasAlreadyOpenIsInItsPlace)
{
    Open();
    const SkillMotion motion = Look();
    EXPECT_FLOAT_EQ(motion.rise, 1.0f);
    EXPECT_FLOAT_EQ(motion.spread, 1.0f);
}

TEST_F(SkillMotionTest, EachCellHasItsPlace)
{
    Open();
    const SkillMotion motion = Look();
    ASSERT_EQ(motion.list.size(), 5u);
    for (int slot = 0; slot < Skills; ++slot)
    {
        const SkillCard& card = motion.list[static_cast<std::size_t>(slot)];
        EXPECT_EQ(card.skill.slot, slot);
        EXPECT_FLOAT_EQ(card.left, LeftOf(slot));
        EXPECT_FLOAT_EQ(card.top, ListTop);
    }
}

TEST_F(SkillMotionTest, TheListClosedWithNoSkillChosenGathersAndFalls)
{
    Open();
    static_cast<void>(Look());
    Close();
    const SkillMotion start = After(Frame);
    EXPECT_TRUE(start.listShown);
    EXPECT_FALSE(start.chosen);
    EXPECT_EQ(start.list.size(), 5u);
    EXPECT_FLOAT_EQ(start.rise, 1.0f);
    EXPECT_FLOAT_EQ(start.spread, 1.0f);

    const SkillMotion gathering = After(100);
    EXPECT_NEAR(gathering.spread, 0.5f, 0.001f);
    EXPECT_NEAR(gathering.rise, 1.0f - (40.0f / 180.0f) * (40.0f / 180.0f), 0.001f);
    EXPECT_TRUE(After(130).listShown);
    ExpectNoList(After(Frame));
}

TEST_F(SkillMotionTest, ASkillChosenInTheListWaitsForItToClose)
{
    Open();
    m_pointed = 3;
    static_cast<void>(Look());
    Choose(3);
    const SkillMotion start = After(Frame);
    EXPECT_TRUE(start.chosen);
    EXPECT_EQ(start.pointed, 3);
    EXPECT_EQ(start.before.slot, 1);
    ASSERT_EQ(start.list.size(), 5u);
    EXPECT_FALSE(start.list[1].skill.chosen);
    EXPECT_TRUE(start.list[3].skill.chosen);
    EXPECT_FLOAT_EQ(start.belt, 0.0f);

    const SkillMotion waiting = After(70);
    EXPECT_FLOAT_EQ(waiting.spread, 1.0f);
    EXPECT_FLOAT_EQ(waiting.belt, 0.0f);
    EXPECT_FLOAT_EQ(waiting.changeSeconds, 0.0f);

    const SkillMotion gathering = After(100);
    EXPECT_NEAR(gathering.spread, 0.5f, 0.001f);
    EXPECT_NEAR(gathering.changeSeconds, 0.09f, 0.001f);
    EXPECT_TRUE(After(130).listShown);
    ExpectNoList(After(Frame));
}

TEST_F(SkillMotionTest, TheHerosOwnSkillCanBeChosenToo)
{
    Open();
    m_pointed = 1;
    static_cast<void>(Look());
    Choose(1);
    const SkillMotion start = After(Frame);
    EXPECT_TRUE(start.chosen);
    EXPECT_EQ(start.pointed, 1);
    EXPECT_FLOAT_EQ(start.changeSeconds, -1.0f) << "it is the same one";
    EXPECT_FLOAT_EQ(After(60).spread, 1.0f);
}

TEST_F(SkillMotionTest, AKeyWithTheListOpenChangesTheSkillAtOnce)
{
    Open();
    static_cast<void>(Look());
    Hold(4);
    const SkillMotion motion = After(20);
    EXPECT_TRUE(motion.listShown);
    EXPECT_FALSE(motion.chosen);
    EXPECT_FLOAT_EQ(motion.rise, 1.0f);
    EXPECT_NEAR(motion.changeSeconds, 0.01f, 0.001f);
}

TEST_F(SkillMotionTest, AListOpenedAsItClosesGoesOnFromWhereItWas)
{
    Open();
    static_cast<void>(Look());
    Close();
    const SkillMotion closing = After(150);
    Open();
    const SkillMotion opening = After(Frame);
    EXPECT_NEAR(opening.rise, closing.rise, 0.15f);
    EXPECT_NEAR(opening.spread, closing.spread, 0.15f);
    const SkillMotion open = After(400);
    EXPECT_FLOAT_EQ(open.rise, 1.0f);
    EXPECT_FLOAT_EQ(open.spread, 1.0f);
}

TEST_F(SkillMotionTest, AListClosedAsItOpensGoesBackFromWhereItWas)
{
    static_cast<void>(Look());
    Open();
    const SkillMotion opening = After(130);
    Close();
    const SkillMotion closing = After(Frame);
    EXPECT_NEAR(closing.rise, opening.rise, 0.05f);
    EXPECT_NEAR(closing.spread, opening.spread, 0.12f);
}

TEST_F(SkillMotionTest, TheMarkIsOnTheHerosAndSlidesToTheOneUnderTheMouse)
{
    Open();
    const SkillMotion still = Look();
    EXPECT_TRUE(still.markShown);
    EXPECT_FLOAT_EQ(still.markLeft, LeftOf(1));
    EXPECT_FLOAT_EQ(still.markTop, ListTop);
    EXPECT_EQ(still.pointed, -1);

    m_pointed = 4;
    EXPECT_EQ(After(Frame).pointed, 4);
    const SkillMotion halfway = After(50);
    EXPECT_NEAR(halfway.markLeft, (LeftOf(1) + LeftOf(4)) / 2.0f, 0.01f);
    EXPECT_FLOAT_EQ(After(50).markLeft, LeftOf(4));

    m_pointed = -1;
    static_cast<void>(After(Frame));
    EXPECT_FLOAT_EQ(After(100).markLeft, LeftOf(1));
}

TEST_F(SkillMotionTest, TheMarkStaysOnTheChosenOneAsTheListCloses)
{
    Open();
    m_pointed = 3;
    static_cast<void>(Look());
    Choose(3);
    const SkillMotion closing = After(100);
    EXPECT_TRUE(closing.markShown);
    EXPECT_FLOAT_EQ(closing.markLeft, LeftOf(3));
}

TEST_F(SkillMotionTest, AListThatMovesTakesItsMarkWithIt)
{
    Open();
    static_cast<void>(Look());
    m_moved = -40.0f;
    const SkillMotion motion = After(Frame);
    EXPECT_FLOAT_EQ(motion.markLeft, LeftOf(1) - 40.0f);
    EXPECT_FLOAT_EQ(motion.list[0].left, LeftOf(0) - 40.0f);
}

TEST_F(SkillMotionTest, WithoutTheHerosInTheListNorTheMouseThereIsNoMark)
{
    Hold(9);
    Open();
    EXPECT_FALSE(Look().markShown);
}

TEST_F(SkillMotionTest, ARavensOrderIsLaterThanASkill)
{
    constexpr int FirstOrder = 0x78;
    Open();
    m_view.ravenOrders.push_back(SkillAt(FirstOrder));
    EXPECT_EQ(Look().orders.size(), 1u);
    m_view.ravenOrders.clear();
    Choose(FirstOrder);
    const SkillMotion motion = After(Frame);
    EXPECT_EQ(motion.side, 1);
    ASSERT_EQ(motion.orders.size(), 1u);
    EXPECT_TRUE(motion.orders[0].skill.chosen);
}

TEST_F(SkillMotionTest, ABarWithoutSkillsHasNoList)
{
    Open();
    static_cast<void>(Look());
    m_view.skillShown = false;
    Close();
    const SkillMotion motion = After(Frame);
    ExpectNoChange(motion);
    ExpectNoList(motion);
}

TEST_F(SkillMotionAcrossTheClockTest, TheClockMayWrap)
{
    static_cast<void>(Look());
    Open();
    static_cast<void>(After(100));
    const SkillMotion motion = After(300);
    EXPECT_FLOAT_EQ(motion.rise, 1.0f);
    EXPECT_FLOAT_EQ(motion.spread, 1.0f);
}
} // namespace
} // namespace Client::Hud
