#include "test_sixty_fps_support.h"

#include "Combat/CombatActionSpeeds.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/LoopTiming.h"
#include "Network/Packet.h"
#include "Pathfinding/PathCell.h"
#include "Tables/ItemCode.h"
#include "support/Bytes.h"
#include "support/UiInput.h"
#include "support/ViewportPackets.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

// ADR 0030: at 60 steps a second the characters and the camera take the original pace's wall time.
namespace
{
using Client::Kernel::StepRate;
using Client::Pathfinding::PathCell;
using Client::Tests::SixtyFps::Instant;
using Client::Tests::SixtyFps::OriginalStep;
using Client::Tests::SixtyFps::PaceRun;
using Client::Tests::SixtyFps::SentPacket;
using Client::Tests::SixtyFps::SharedInstant;
using namespace std::chrono_literals;

// Lorencia's free floor outside the safe zone (GameT16MapWalk).
constexpr std::uint8_t FieldX = 70;
constexpr std::uint8_t FieldY = 70;
constexpr std::uint8_t Lorencia = 0;
constexpr int WalkCells = 10;

// Ten cells from the field, the first `turn` of them east and the rest along (dx, dy).
std::vector<PathCell> TenCellsFromTheField(int dx, int dy, int turn = 0)
{
    std::vector<PathCell> cells{{FieldX, FieldY}};
    for (int cell = 1; cell <= WalkCells; ++cell)
    {
        const PathCell last = cells.back();
        const int x = last.x + (cell <= turn ? 1 : dx);
        const int y = last.y + (cell <= turn ? 0 : dy);
        cells.push_back({static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y)});
    }
    return cells;
}

struct Walk
{
    std::optional<Instant> arrival;
    // The hero's position at each instant both paces share.
    std::vector<glm::vec3> shared;
};

// The hero, a Magic Gladiator (it runs after 40 original steps, 0x4f37c0), on the path's first step; nothing if the
// world could not be entered.
std::unique_ptr<PaceRun> HeroWalking(StepRate rate, std::span<const PathCell> cells)
{
    auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return nullptr;
    run->Hero().characterClass = static_cast<std::uint8_t>(Client::Kernel::CharacterClass::MagicGladiator);
    run->Walk(cells);
    return run;
}

// The hero walks the path to its last cell.
Walk WalkAt(StepRate rate, std::span<const PathCell> cells)
{
    const auto run = HeroWalking(rate, cells);
    if (run == nullptr)
        return {};
    Walk walk;
    walk.arrival = run->RunUntil(
        [&run, &walk]()
        {
            if (run->Now() % SharedInstant == Instant{})
                walk.shared.push_back(run->Hero().position);
            return run->Hero().movement == 0;
        },
        10s);
    EXPECT_EQ(run->Hero().cellX, cells.back().x);
    EXPECT_EQ(run->Hero().cellY, cells.back().y);
    return walk;
}

// MovePath (0x4ea270) checks the arrival before the step moves the hero (0x508a80), so the original notices it one 40
// ms step late, on a 40 ms grid: at 60 it is noticed sooner, never later.
void ExpectTheSameArrival(Instant sixty, Instant original, const ::testing::Message& what)
{
    EXPECT_LE(sixty, original + Client::Kernel::StepLength(StepRate::Sixty)) << what;
    EXPECT_GE(sixty, original - 2 * OriginalStep) << what;
}

TEST(SixtyFpsMotionTest, AWalkArrivesAtTheSameInstant)
{
    constexpr float OneRunningStep = 15.0f;
    // Straight, diagonal, and an elbow whose turn MovePath eases over the subpoints.
    for (const auto& [dx, dy, turn] : {std::tuple{1, 0, 0}, std::tuple{1, 1, 0}, std::tuple{0, 1, 5}})
    {
        const auto cells = TenCellsFromTheField(dx, dy, turn);
        const Walk original = WalkAt(StepRate::Original, cells);
        ASSERT_TRUE(original.arrival.has_value()) << dx << "," << dy << " turn " << turn;
        const Walk sixty = WalkAt(StepRate::Sixty, cells);
        ASSERT_TRUE(sixty.arrival.has_value()) << dx << "," << dy << " turn " << turn;
        ExpectTheSameArrival(*sixty.arrival, *original.arrival,
                             ::testing::Message() << dx << "," << dy << " turn " << turn);
        ASSERT_GE(sixty.shared.size(), original.shared.size() - 1) << dx << "," << dy << " turn " << turn;
        for (std::size_t sample = 0; sample + 1 < original.shared.size(); ++sample)
            EXPECT_LT(glm::distance(glm::vec2(sixty.shared[sample]), glm::vec2(original.shared[sample])),
                      OneRunningStep)
                << dx << "," << dy << " turn " << turn << " at " << sample;
    }
}

// The step that put a walker on its last cell, and the walking step before it.
struct LastSteps
{
    float onto = 0.0f;
    float walking = 0.0f;
};

// MovePath (0x4ea270) puts the walker on its last cell from within 20 units, no more than two of the original's walking
// steps (the hero's 12 units, a spider's 10).
constexpr float LongestSnap = 2.0f;

// Steps until the walker stops, after it set out.
LastSteps StepsUntilTheStop(PaceRun& run, const Client::Kernel::ActorState& walker)
{
    LastSteps steps;
    glm::vec2 last(walker.position);
    bool setOut = walker.movement != 0;
    std::ignore = run.RunUntil(
        [&walker, &steps, &last, &setOut]()
        {
            const glm::vec2 now(walker.position);
            steps.walking = steps.onto;
            steps.onto = glm::distance(now, last);
            last = now;
            setOut = setOut || walker.movement != 0;
            return setOut && walker.movement == 0;
        },
        run.Now() + 10s);
    return steps;
}

TEST(SixtyFpsMotionTest, AWalkEndsWithoutALunge)
{
    for (const auto& [dx, dy, turn] : {std::tuple{1, 0, 0}, std::tuple{1, 1, 0}, std::tuple{0, 1, 5}})
    {
        const auto cells = TenCellsFromTheField(dx, dy, turn);
        for (const StepRate rate : {StepRate::Original, StepRate::Sixty})
        {
            const auto run = HeroWalking(rate, cells);
            ASSERT_NE(run, nullptr);
            const LastSteps steps = StepsUntilTheStop(*run, run->Hero());
            ASSERT_EQ(run->Hero().movement, 0);
            ASSERT_GT(steps.walking, 0.0f);
            EXPECT_LE(steps.onto, LongestSnap * steps.walking)
                << dx << "," << dy << " turn " << turn << " at " << static_cast<int>(rate);
        }
    }
}

// The instant the hero reaches the path's last cell, with the pace switched to the next of `paces` every second.
std::optional<Instant> ArrivalSwitchingEverySecond(std::span<const StepRate> paces, std::span<const PathCell> cells)
{
    const auto run = HeroWalking(paces.front(), cells);
    if (run == nullptr)
        return std::nullopt;
    const auto arrived = [&run]() { return run->Hero().movement == 0; };
    for (const StepRate next : paces.subspan(1))
    {
        if (const auto arrival = run->RunUntil(arrived, run->Now() + 1s))
            return arrival;
        run->UsePace(next);
    }
    return run->RunUntil(arrived, 10s);
}

// The Options window's switch at 1 s and at 2 s of a walk of about 3 s.
TEST(SixtyFpsMotionTest, SwitchingMidWalkKeepsTheArrival)
{
    const auto cells = TenCellsFromTheField(1, 0);
    const std::array original{StepRate::Original};
    const std::array switched{StepRate::Sixty, StepRate::Original, StepRate::Sixty};
    const auto expected = ArrivalSwitchingEverySecond(original, cells);
    ASSERT_TRUE(expected.has_value());
    ASSERT_GT(*expected, Instant{2s});
    const auto actual = ArrivalSwitchingEverySecond(switched, cells);
    ASSERT_TRUE(actual.has_value());
    ExpectTheSameArrival(*actual, *expected, ::testing::Message() << "switched");
}

// The hero's Satan (13, 1), the pet that hangs from it (0x50dfa9) and advances every drawn frame (0x5099a2): its frame
// after 3 s of drawing. The original draws at 3 s before its step at 3.04 s.
float PetFrameAt(StepRate rate)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return -1.0f;
    run->Hero().pet.model = Client::Tables::ItemModel(13, 1);
    run->RunFor(rate == StepRate::Original ? 3s + OriginalStep : 3s);
    return run->Hero().pet.animation.frame;
}

TEST(SixtyFpsMotionTest, APetAdvancesTheSameKeysPerSecond)
{
    const float original = PetFrameAt(StepRate::Original);
    const float sixty = PetFrameAt(StepRate::Sixty);
    EXPECT_GT(original, 0.0f);
    EXPECT_NEAR(sixty, original, 0.01f);
}

// The camera's shake (0x7d325c8) 200 ms after a hit left it at 1.
float ShakeAfterAHit(StepRate rate)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return -1.0f;
    run->CameraInput().shake = 1.0f;
    run->RunFor(SharedInstant);
    return run->CameraInput().shake;
}

// The logic steps (0x637f91) the cloth wind's stage counted in a second.
std::int32_t LogicStepsInASecond(StepRate rate)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return -1;
    const std::int32_t before = run->Cloth().logicSteps;
    run->RunFor(1s);
    return run->Cloth().logicSteps - before;
}

// 0x637cec: the wind, the water's texture frame and the logic step count go on the original's 40 ms steps, which the
// preludes, the helpers and the fauna read as such.
TEST(SixtyFpsMotionTest, TheLogicStepsCountTheOriginalSteps)
{
    EXPECT_EQ(LogicStepsInASecond(StepRate::Original), 25);
    EXPECT_EQ(LogicStepsInASecond(StepRate::Sixty), 25);
}

// 0x636dce: the shake shrinks to a fifth on each step, 0.2^5 in 200 ms.
TEST(SixtyFpsMotionTest, TheCameraShakeCalmsInTheSameTime)
{
    const float original = ShakeAfterAHit(StepRate::Original);
    const float sixty = ShakeAfterAHit(StepRate::Sixty);
    EXPECT_GT(original, 0.0f);
    EXPECT_NEAR(sixty / original, 1.0f, 1e-4f);
}

constexpr std::uint16_t MonsterKey = 0x1234;
constexpr std::uint8_t Spider = 3;
constexpr Client::Network::Opcode AttackOpcode{0xd7};
// A Dark Knight's attack speed is its agility over 15 (0x54fd40).
constexpr int DarkKnightAgilityPerSpeed = 15;

// 5 s of the hero holding the click on a spider next to it, 200 ms after it came, with the attack speed: the packets it
// sends.
std::vector<SentPacket> AttacksAt(StepRate rate, std::uint16_t attackSpeed)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return {};
    // A Dark Knight with a short sword: its swing takes the attack speed's share (0x4f3f80).
    run->Hero().characterClass = static_cast<std::uint8_t>(Client::Kernel::CharacterClass::DarkKnight);
    run->Hero().hands[0].model = Client::Tables::ItemModel(0, 1);
    run->World().OwnCharacter().characterClass = static_cast<std::uint8_t>(Client::Kernel::CharacterClass::DarkKnight);
    run->World().OwnCharacter().agility = static_cast<std::uint16_t>(attackSpeed * DarkKnightAgilityPerSpeed);
    run->World().OwnCharacter().attackSpeed = attackSpeed;
    Client::Combat::RefreshCombatActionSpeeds(run->World(), run->Random());
    const std::array<Client::Tests::MonsterRecordBytes, 1> spider{{{.key = MonsterKey,
                                                                    .isNew = true,
                                                                    .typeLow = Spider,
                                                                    .x = FieldX + 1,
                                                                    .y = FieldY,
                                                                    .targetX = FieldX + 1,
                                                                    .targetY = FieldY}}};
    run->Receive(Client::Network::Packet(Client::Tests::MonstersPacket(spider)).TakeBytes(), false);
    const auto& actors = run->World().Actors();
    const auto victim =
        std::ranges::find_if(actors, [](const auto& actor) { return actor.alive && actor.key == MonsterKey; });
    EXPECT_NE(victim, actors.end());
    if (victim == actors.end())
        return {};
    const auto chosen = static_cast<std::int32_t>(victim - actors.begin());
    run->beforeEachStep = [&run, chosen]() { run->World().SelectedTargets()[2] = chosen; };
    // The characters' step marks the spider's cell (0x508f49) before the click, as in a game where it came earlier.
    run->RunFor(SharedInstant);
    Client::Tests::MoveMouse(run->Input(), 320, 200);
    Client::Tests::PressLeft(run->Input());
    run->RunFor(5s);
    return run->Packets();
}

std::size_t CountOf(const std::vector<SentPacket>& packets, Client::Network::Opcode opcode)
{
    return static_cast<std::size_t>(
        std::ranges::count_if(packets, [opcode](const SentPacket& sent) { return sent.packet.Opcode() == opcode; }));
}

// The gaps between the attack packets (C1 D7, after the C1 D3 that turns the hero).
std::vector<std::chrono::nanoseconds> AttackGaps(const std::vector<SentPacket>& packets)
{
    std::vector<std::chrono::nanoseconds> gaps;
    std::optional<std::chrono::nanoseconds> last;
    for (const SentPacket& sent : packets)
    {
        if (sent.packet.Opcode() != AttackOpcode)
            continue;
        if (last)
            gaps.push_back(sent.at - *last);
        last = sent.at;
    }
    return gaps;
}

// ADR 0030: at 60 the hero decides and its body takes its keys on every step, so an attack ends on the first 1/60 s
// step past its last key instead of the first 40 ms one: each attack takes the original's time to within one original
// step, at any attack speed.
TEST(SixtyFpsMotionTest, AnAttackTakesTheOriginalsTimeToWithinAStep)
{
    for (const std::uint16_t attackSpeed : {std::uint16_t{0}, std::uint16_t{50}, std::uint16_t{150}})
    {
        const auto original = AttacksAt(StepRate::Original, attackSpeed);
        const auto sixty = AttacksAt(StepRate::Sixty, attackSpeed);
        ASSERT_GT(CountOf(original, AttackOpcode), 2u) << attackSpeed;
        ASSERT_FALSE(sixty.empty()) << attackSpeed;
        EXPECT_LT(std::chrono::abs(sixty.front().at - original.front().at), OriginalStep) << attackSpeed;
        const auto originalGaps = AttackGaps(original);
        const auto sixtyGaps = AttackGaps(sixty);
        ASSERT_GE(sixtyGaps.size() + 1, originalGaps.size()) << attackSpeed;
        for (std::size_t gap = 0; gap < std::min(originalGaps.size(), sixtyGaps.size()); ++gap)
            EXPECT_LT(std::chrono::abs(sixtyGaps[gap] - originalGaps[gap]), OriginalStep) << attackSpeed << " " << gap;
        for (std::size_t sent = 0; sent < std::min(original.size(), sixty.size()); ++sent)
            EXPECT_EQ(sixty[sent].packet.Opcode(), original[sent].packet.Opcode()) << attackSpeed << " " << sent;
    }
}

constexpr std::uint8_t SpiderX = FieldX + 2;

// A spider two cells east of the hero; nothing if it did not come.
const Client::Kernel::ActorState* SpiderBesideTheHero(PaceRun& run)
{
    const std::array<Client::Tests::MonsterRecordBytes, 1> spider{{{.key = MonsterKey,
                                                                    .isNew = true,
                                                                    .typeLow = Spider,
                                                                    .x = SpiderX,
                                                                    .y = FieldY,
                                                                    .targetX = SpiderX,
                                                                    .targetY = FieldY}}};
    run.Receive(Client::Network::Packet(Client::Tests::MonstersPacket(spider)).TakeBytes(), false);
    const auto& actors = run.World().Actors();
    const auto found =
        std::ranges::find_if(actors, [](const auto& actor) { return actor.alive && actor.key == MonsterKey; });
    EXPECT_NE(found, actors.end());
    return found == actors.end() ? nullptr : &*found;
}

// The steps of a second in which a spider beside the hero changed its pose (its action or its frame), out of all.
std::pair<int, int> SpiderPosesInASecond(StepRate rate)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return {};
    const auto* spider = SpiderBesideTheHero(*run);
    if (spider == nullptr)
        return {};
    const auto& animation = spider->animation;
    std::pair<int, int> poses{};
    auto last = std::make_pair(animation.action, animation.frame);
    bool before = true;
    // Before each step it looks at what the last one left; the first has nothing before it.
    const auto count = [&animation, &last, &poses, &before]()
    {
        const auto now = std::make_pair(animation.action, animation.frame);
        if (!before)
        {
            poses.first += now != last ? 1 : 0;
            ++poses.second;
        }
        before = false;
        last = now;
    };
    run->beforeEachStep = count;
    run->RunFor(1s);
    count();
    return poses;
}

// ADR 0030: at 60 a monster's body takes its keys on every step, and every draw shows a new pose.
TEST(SixtyFpsMotionTest, AMonsterPosesInEveryStep)
{
    const auto [changed, steps] = SpiderPosesInASecond(StepRate::Sixty);
    EXPECT_GE(steps, 59);
    EXPECT_EQ(changed, steps);
}

// The server's D3 (0x4c6790) sends the spider four cells east and two north, to face the way it walks there: direction
// 4, 135°, in the byte's high half.
constexpr int SpiderWalkX = 4;
constexpr int SpiderWalkY = 2;
constexpr int AlongTheWalk = 0x40;
// From there a monster walks one more step on the server's direction (0x508a80) before it stands.
constexpr float LongestMonsterStepOnto = LongestSnap + 1.0f;
// ADR 0030, item 12: at 60 the snap is no longer than its stride, and the step on takes only what the snap left of it.
constexpr float LongestSmoothStepOnto = 1.0f + 1e-3f;

TEST(SixtyFpsMotionTest, AMonsterEndsItsWalkWithoutALunge)
{
    for (const StepRate rate : {StepRate::Original, StepRate::Sixty})
    {
        const auto run = std::make_unique<PaceRun>(rate);
        run->Enter(Lorencia, FieldX, FieldY);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        const auto* spider = SpiderBesideTheHero(*run);
        ASSERT_NE(spider, nullptr);
        run->RunFor(SharedInstant);
        run->Receive(Client::Tests::Bytes({0xc1, 8, 0xd3, MonsterKey >> 8, MonsterKey & 0xff, SpiderX + SpiderWalkX,
                                           FieldY + SpiderWalkY, AlongTheWalk}),
                     false);
        const LastSteps steps = StepsUntilTheStop(*run, *spider);
        ASSERT_EQ(spider->movement, 0);
        ASSERT_GT(steps.walking, 0.0f);
        const float longest = rate == StepRate::Sixty ? LongestSmoothStepOnto : LongestMonsterStepOnto;
        EXPECT_LE(steps.onto, longest * steps.walking) << static_cast<int>(rate);
    }
}

// After 40 original steps standing (0x59b36d), the hero turns to the mouse.
std::optional<Instant> FacingTheMouseAfterAWalk(StepRate rate)
{
    const auto run = HeroWalking(rate, TenCellsFromTheField(1, 0));
    if (run == nullptr)
        return std::nullopt;
    const auto& hero = run->Hero();
    const auto arrival = run->RunUntil([&hero]() { return hero.movement == 0; }, 10s);
    if (!arrival)
        return std::nullopt;
    const float arrivalYaw = hero.angles.z;
    const auto turn = run->RunUntil([&hero, arrivalYaw]() { return hero.angles.z != arrivalYaw; }, *arrival + 5s);
    if (!turn)
        return std::nullopt;
    return *turn - *arrival;
}

TEST(SixtyFpsMotionTest, AStandingHeroTurnsToTheMouseAfterTheOriginalsTime)
{
    const auto original = FacingTheMouseAfterAWalk(StepRate::Original);
    ASSERT_TRUE(original.has_value());
    const auto sixty = FacingTheMouseAfterAWalk(StepRate::Sixty);
    ASSERT_TRUE(sixty.has_value());
    EXPECT_LT(std::chrono::abs(*sixty - *original), OriginalStep);
}
} // namespace
