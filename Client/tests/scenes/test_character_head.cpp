#include "Kernel/CharacterHead.h"

#include "Crt/CrtRandom.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Math/X87.h"
#include "Math/OriginalAngles.h"

#include "support/WorldObjectVectors.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

// Client::Kernel::StepCharacterHead against the real code of the emulated main.exe: the stretch of 0x505de0 that
// moves the head (0x5068eb..0x5069ab), with 0x4e96f0 and 0x4e9560, bit for bit (tests/vectors/world55/head.txt, from
// Client/docs/research/scripts/login/make_head_vectors.py).
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::CharacterHead;
using Client::Kernel::StepCharacterHead;

std::uint32_t Hex(const std::string& text)
{
    return static_cast<std::uint32_t>(std::stoul(text, nullptr, 16));
}

float FromBits(const std::string& text)
{
    return std::bit_cast<float>(Hex(text));
}

using Client::Math::Bits;

TEST(CharacterHeadTest, TurnsLikeTheBinary)
{
    std::ifstream file(Client::Tests::World55VectorsDir() / "head.txt");
    ASSERT_TRUE(file.is_open());
    std::string line;
    ASSERT_TRUE(std::getline(file, line));
    ASSERT_EQ(line, "head 1");
    std::size_t cases = 0;
    std::size_t steps = 0;
    std::size_t sorted = 0;
    while (std::getline(file, line) && line != "end")
    {
        std::istringstream head(line);
        std::string word;
        std::string seed;
        std::string kind;
        int count = 0;
        int hero = 0;
        head >> word >> seed >> kind >> count >> hero;
        ASSERT_EQ(word, "case");
        ++cases;
        CrtRandom random(Hex(seed));
        CharacterHead state;
        if (kind == "walk")
        {
            // make_head_vectors.py's starting states.
            const std::size_t index = cases - 1;
            const glm::vec2 heads[] = {{0.0f, 0.0f}, {0.0f, 0.0f}, {350.0f, 10.0f}, {300.0f, 5.0f}};
            const glm::vec2 targets[] = {{0.0f, 0.0f}, {0.0f, 0.0f}, {20.0f, 340.0f}, {10.0f, 200.0f}};
            ASSERT_LT(index, std::size(heads));
            state.angles = heads[index];
            state.target = targets[index];
        }
        for (int step = 0; step < count; ++step)
        {
            ASSERT_TRUE(std::getline(file, line));
            std::istringstream row(line);
            std::string state32;
            row >> word >> state32;
            ASSERT_EQ(word, "step");
            if (kind == "pairs")
            {
                std::string a;
                std::string b;
                std::string c;
                std::string d;
                row >> a >> b >> c >> d;
                state.angles = {FromBits(a), FromBits(b)};
                state.target = {FromBits(c), FromBits(d)};
            }
            const glm::vec2 before = state.target;
            StepCharacterHead(state, hero == 0, random);
            if (state.target != before)
            {
                ++sorted;
            }
            std::string values[4];
            row >> values[0] >> values[1] >> values[2] >> values[3];
            const std::string where = "caso " + std::to_string(cases) + ", paso " + std::to_string(step);
            ASSERT_EQ(random.State(), Hex(state32)) << where << ": el rand()";
            EXPECT_EQ(Bits(state.angles.x), Hex(values[0])) << where << ": la cabeza x";
            EXPECT_EQ(Bits(state.angles.y), Hex(values[1])) << where << ": la cabeza y";
            EXPECT_EQ(Bits(state.target.x), Hex(values[2])) << where << ": el blanco x";
            EXPECT_EQ(Bits(state.target.y), Hex(values[3])) << where << ": el blanco y";
            ++steps;
        }
    }
    EXPECT_EQ(cases, 6u);
    EXPECT_EQ(steps, 3400u);
    EXPECT_GT(sorted, 40u) << "los pasos seguidos sortean blancos nuevos";
}

// The hero does not draw: no rand(), and the head keeps turning toward the target it had.
TEST(CharacterHeadTest, TheHeroOnlyTurns)
{
    CrtRandom random(3);
    const std::uint32_t before = random.State();
    CharacterHead state{.angles = {0.0f, 0.0f}, .target = {50.0f, 10.0f}};

    StepCharacterHead(state, false, random);

    EXPECT_EQ(random.State(), before);
    EXPECT_FLOAT_EQ(state.angles.x, 10.0f);
    EXPECT_FLOAT_EQ(state.angles.y, 2.0f);
}

// ADR 0030: at 60 a head turns as far in the same wall time, 200 ms here (five steps of 40 ms, twelve of 1/60 s).
TEST(CharacterHeadTest, AtSixtyAHeadTurnsAsFarInTheSameTime)
{
    using Client::Kernel::StepRate;
    using Client::Kernel::StepTime;
    constexpr int OriginalSteps = 5;
    constexpr int SixtySteps = 12;
    constexpr float Tolerance = 0.01f;
    CrtRandom random(3);
    CharacterHead original{.angles = {0.0f, 0.0f}, .target = {100.0f, 30.0f}};
    CharacterHead sixty = original;
    StepTime time(StepRate::Sixty);

    for (int step = 0; step < OriginalSteps; ++step)
        StepCharacterHead(original, false, random);
    for (int step = 0; step < SixtySteps; ++step)
    {
        time.Advance();
        StepCharacterHead(sixty, false, random, time);
    }

    EXPECT_NEAR(sixty.angles.x, original.angles.x, Tolerance);
    EXPECT_NEAR(sixty.angles.y, original.angles.y, Tolerance);
}

// ADR 0030: at 60 a head looks somewhere new as often in a second as at 25 (one step in 32, at random).
TEST(CharacterHeadTest, AtSixtyAHeadLooksSomewhereNewAsOftenInASecond)
{
    using Client::Kernel::StepRate;
    using Client::Kernel::StepTime;
    constexpr int Seconds = 200;
    const auto lookedAway = [](StepRate rate, int steps)
    {
        CrtRandom random(7);
        StepTime time(rate);
        CharacterHead head;
        int looks = 0;
        for (int step = 0; step < steps; ++step)
        {
            time.Advance();
            const glm::vec2 before = head.target;
            StepCharacterHead(head, true, random, time);
            looks += head.target != before ? 1 : 0;
        }
        return looks;
    };
    const int original = lookedAway(StepRate::Original, Seconds * 25);
    const int sixty = lookedAway(StepRate::Sixty, Seconds * 60);

    EXPECT_NEAR(sixty, original, original / 6);
}

// 0x4e96f0: the difference, or the way round the other side, and with the third argument, unsigned.
TEST(CharacterHeadTest, TheAngleDistanceTakesTheShortWay)
{
    using Client::Math::AngleDistance;
    EXPECT_EQ(AngleDistance(10.0f, 50.0f, true), 40.0);
    EXPECT_EQ(AngleDistance(50.0f, 10.0f, false), -40.0);
    EXPECT_EQ(AngleDistance(50.0f, 10.0f, true), 40.0);
    EXPECT_EQ(AngleDistance(10.0f, 350.0f, true), 20.0);
    EXPECT_EQ(AngleDistance(350.0f, 10.0f, true), 20.0);
    EXPECT_EQ(AngleDistance(-10.0f, 10.0f, true), 20.0) << "−10 pasa a 350, y 350 − 180 > 10: 360 − 350 + 10";
}
} // namespace
