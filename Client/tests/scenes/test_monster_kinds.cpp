#include "Monsters/MonsterKinds.h"

#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Math/X87.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// Client::Monsters: the tables of 0x5141e0 and of its six event creators, and the 0x5140c0 tail (04, "Los monstruos y
// los NPC que entran").
namespace
{
using Client::Crt::CrtRandom;
using Client::Monsters::MonsterCreationContext;
using Client::Monsters::MonsterCreationOf;
using Client::Monsters::MonsterStep;
using Client::Monsters::MonsterStepKind;
using Client::Monsters::ResolveMonsterSteps;

constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
constexpr std::int32_t Tarkan = 8;
constexpr std::int32_t DevilSquare = 9;
constexpr std::int32_t BloodCastle1 = 11;
constexpr std::int32_t BloodCastle7 = 17;
constexpr std::int32_t CastleSiege = 30;
constexpr std::int32_t Crywolf = 34;

std::vector<MonsterStep> Resolve(std::int32_t type, std::int32_t world, CrtRandom& random, std::int32_t x = 0)
{
    auto steps = ResolveMonsterSteps(MonsterCreationOf(type, Client::Maps::MapId{world}),
                                     MonsterCreationContext{Client::Maps::MapId{world}, x, false}, random);
    EXPECT_TRUE(steps.HasValue()) << (steps.HasValue() ? "" : steps.Error());
    return steps.HasValue() ? steps.Value() : std::vector<MonsterStep>{};
}

std::vector<MonsterStep> Resolve(std::int32_t type, std::int32_t world)
{
    CrtRandom random(1);
    return Resolve(type, world, random);
}

const MonsterStep* Find(const std::vector<MonsterStep>& steps, MonsterStepKind kind, std::uint16_t offset = 0)
{
    const auto found = std::ranges::find_if(
        steps, [&](const MonsterStep& step)
        { return step.kind == kind && (kind != MonsterStepKind::Write || step.offset == offset); });
    return found == steps.end() ? nullptr : &*found;
}

using Client::Math::Bits;

// The switch's types go from 0 to 301 and all 124 non-default cases appear.
TEST(MonsterKindsTest, EveryCaseCreatesOnceAfterItsLoads)
{
    std::set<std::uint32_t> cases;
    auto check = [](const Client::Monsters::MonsterKind& kind)
    {
        std::size_t creates = 0;
        for (const MonsterStep& step : kind.steps)
        {
            if (step.kind == MonsterStepKind::Create)
                ++creates;
            if ((step.kind == MonsterStepKind::LoadMonster || step.kind == MonsterStepKind::LoadNpc) && creates != 0)
                ADD_FAILURE() << "el tipo " << kind.type << " carga después de crear";
        }
        EXPECT_EQ(creates, 1u) << "el tipo " << kind.type;
    };
    for (const auto& kind : Client::Monsters::MainMonsterKinds())
    {
        EXPECT_GE(kind.type, 0);
        EXPECT_LE(kind.type, 301);
        check(kind);
        if (kind.address != 0x516e2a)
            cases.insert(kind.address);
    }
    EXPECT_EQ(cases.size(), 124u);
    check(Client::Monsters::DefaultMonsterKind());
    for (const auto& event : Client::Monsters::EventMonsterKinds())
        check(event.kind);
}

// 0x515a1f (Lorencia): Monster10 in model 0x15b, the name at 0x6c8aa0 and scale 0.4. No rand().
TEST(MonsterKindsTest, ASimpleCaseLoadsCreatesNamesAndScales)
{
    CrtRandom random(7);
    const auto steps = Resolve(3, Lorencia, random);
    ASSERT_EQ(steps.size(), 4u);
    EXPECT_EQ(steps[0].kind, MonsterStepKind::LoadMonster);
    EXPECT_EQ(steps[0].value, 9u);
    EXPECT_EQ(steps[1].kind, MonsterStepKind::Create);
    EXPECT_EQ(steps[1].value, 0x15bu);
    EXPECT_EQ(steps[1].address, 0x515a36u);
    EXPECT_EQ(steps[2].kind, MonsterStepKind::Name);
    EXPECT_EQ(steps[2].extra, 0x6c8aa0u);
    EXPECT_EQ(steps[2].text.size(), 4u);
    EXPECT_EQ(steps[3].offset, 0xc);
    EXPECT_EQ(steps[3].value, Bits(0.4f));
    EXPECT_EQ(random.State(), CrtRandom(7).State());
}

// 0x515e74: 14 is a player (0x20a) with suffix 209 at +4, +0x38a at 1 and both hands.
TEST(MonsterKindsTest, AGuardIsAPlayerModelWithItsSuffixAndHands)
{
    const auto steps = Resolve(14, Devias);
    ASSERT_NE(Find(steps, MonsterStepKind::Create), nullptr);
    EXPECT_EQ(Find(steps, MonsterStepKind::Create)->value, 0x20au);
    EXPECT_EQ(Find(steps, MonsterStepKind::LoadMonster), nullptr);
    ASSERT_NE(Find(steps, MonsterStepKind::Write, 0x4), nullptr);
    EXPECT_EQ(Find(steps, MonsterStepKind::Write, 0x4)->value, 209u);
    EXPECT_EQ(Find(steps, MonsterStepKind::Write, 0x38a)->value, 1u);
    EXPECT_EQ(Find(steps, MonsterStepKind::Write, 0x2b8)->value, 0x218u);
    EXPECT_EQ(Find(steps, MonsterStepKind::Write, 0x2d8)->value, 0xe16u);
}

// 0x516e2a: the default loads Monster01 and creates 0x152; 0, 4 and 8 also write their name and weapon.
TEST(MonsterKindsTest, TheDefaultCreatesMonster01AndOnlyTheZeroFourAndEightAddMore)
{
    const auto plain = Resolve(399, Lorencia);
    ASSERT_EQ(plain.size(), 2u);
    EXPECT_EQ(plain[0].value, 0u);
    EXPECT_EQ(plain[1].value, 0x152u);
    EXPECT_EQ(MonsterCreationOf(76, Client::Maps::MapId{Devias}).kind.address, 0x516e2au);
    EXPECT_EQ(Resolve(76, Devias).size(), 2u);
    const auto four = Resolve(4, Lorencia);
    EXPECT_EQ(Find(four, MonsterStepKind::Write, 0x2b8)->value, 0x819u);
    EXPECT_EQ(Find(four, MonsterStepKind::Write, 0x1d6)->value, 1u);
    EXPECT_EQ(Find(Resolve(8, Lorencia), MonsterStepKind::Write, 0x78)->value, 1u);
}

// 0x51536b: 34 dresses (0x512930) and only in Devil Square (map 9) then sets the scale to 1 (0x51542a).
TEST(MonsterKindsTest, TheCursedWizardScalesOnlyInDevilSquare)
{
    const auto devias = Resolve(34, Devias);
    ASSERT_NE(Find(devias, MonsterStepKind::Dress), nullptr);
    EXPECT_EQ(Find(devias, MonsterStepKind::Write, 0xc), nullptr);
    const auto square = Resolve(34, DevilSquare);
    ASSERT_EQ(square.back().kind, MonsterStepKind::Write);
    EXPECT_EQ(square.back().offset, 0xc);
    EXPECT_EQ(square.back().value, Bits(1.0f));
    EXPECT_EQ(square.back().address, 0x51542au);
}

// 0x5146be..0x5146db: +0x2ba to 8 in the seven Blood Castles, 11 to 17; the original's (map − 10) / 3 == 0 covered 8 to
// 12 instead (Q-C846, fixed).
TEST(MonsterKindsTest, TheSpiritKnightWeaponLevelCoversEveryBloodCastle)
{
    for (const std::int32_t world : {BloodCastle1, 12, 13, 14, 15, 16, BloodCastle7})
        EXPECT_EQ(Find(Resolve(88, world), MonsterStepKind::Write, 0x2ba)->value, 8u) << world;
    for (const std::int32_t world : {Lorencia, Devias, 7, Tarkan, DevilSquare, 10, 18})
        EXPECT_EQ(Find(Resolve(88, world), MonsterStepKind::Write, 0x2ba)->value, 0u) << world;
}

// 0x439df0 handles Kalima (144 to 149 and its own) on any map, before the switch.
TEST(MonsterKindsTest, KalimaMonstersComeFromTheirCreatorInEveryMap)
{
    for (const std::int32_t world : {Lorencia, Devias, 24})
    {
        const auto creation = MonsterCreationOf(144, Client::Maps::MapId{world});
        EXPECT_EQ(creation.creator, 0x439df0u);
        EXPECT_EQ(creation.kind.address, 0x439e1eu);
    }
    const auto steps = Resolve(144, Lorencia);
    EXPECT_EQ(steps[0].value, 0x3fu);
    EXPECT_EQ(steps[1].value, 0x191u);
}

// 0x42d070 only on map 30: 104 creates model 0xb; on another map it goes to the default.
TEST(MonsterKindsTest, TheSiegeCreatorOnlyRunsInMapThirty)
{
    EXPECT_EQ(MonsterCreationOf(104, Client::Maps::MapId{CastleSiege}).creator, 0x42d070u);
    const auto siege = Resolve(104, CastleSiege);
    ASSERT_EQ(siege.size(), 3u);
    EXPECT_EQ(siege[0].value, 0xbu);
    EXPECT_EQ(MonsterCreationOf(104, Client::Maps::MapId{Lorencia}).creator, 0x5141e0u);
    EXPECT_EQ(MonsterCreationOf(104, Client::Maps::MapId{Lorencia}).kind.address, 0x516e2au);
}

// 0x42d244: war keeps the height of 217/218; in peace it lowers 100. No rand().
TEST(MonsterKindsTest, TheSiegeGateRetainsItsHeightDuringWar)
{
    for (const std::int32_t type : {217, 218})
    {
        CrtRandom random(1);
        const auto on = ResolveMonsterSteps(MonsterCreationOf(type, Client::Maps::MapId{CastleSiege}),
                                            MonsterCreationContext{Client::Maps::MapId{CastleSiege}, 0, true}, random);
        ASSERT_TRUE(on.HasValue()) << on.Error();
        EXPECT_EQ(Find(on.Value(), MonsterStepKind::Lower), nullptr);
        EXPECT_EQ(random.State(), 1u);
        const auto off = Resolve(type, CastleSiege);
        ASSERT_NE(Find(off, MonsterStepKind::Lower), nullptr);
        EXPECT_EQ(Find(off, MonsterStepKind::Lower)->value, Bits(100.0f));
    }
}

// 0x42d579/0x42d6b7: 283 visible only in war; 288 ends visible in both states (double write in the original).
TEST(MonsterKindsTest, TheSiegeMonstersSelectTheirNativeVisibility)
{
    for (const bool war : {false, true})
    {
        CrtRandom random(1);
        for (const std::int32_t type : {283, 288})
        {
            const auto steps =
                ResolveMonsterSteps(MonsterCreationOf(type, Client::Maps::MapId{CastleSiege}),
                                    MonsterCreationContext{Client::Maps::MapId{CastleSiege}, 0, war}, random);
            ASSERT_TRUE(steps.HasValue()) << steps.Error();
            std::uint32_t visibility = 0;
            for (const auto& step : steps.Value())
                if (step.kind == MonsterStepKind::Write && step.offset == 0x58)
                    visibility = step.value;
            EXPECT_EQ(visibility, (type == 288 || war) ? 0xffffffffu : 0xfffffffeu);
        }
        EXPECT_EQ(random.State(), 1u);
    }
}

// 0x4313cc..0x4313ee: in Crywolf, 348 faces 180 on creation and, with X at 62 or 183, turns +0x24 to 90.
TEST(MonsterKindsTest, TheCrywolfStatueTurnsAtTwoColumns)
{
    for (const std::int32_t x : {62, 183})
    {
        CrtRandom random(1);
        const auto steps = Resolve(348, Crywolf, random, x);
        ASSERT_NE(Find(steps, MonsterStepKind::Write, 0x24), nullptr) << x;
        EXPECT_EQ(Find(steps, MonsterStepKind::Write, 0x24)->value, Bits(90.0f));
        EXPECT_EQ(Find(steps, MonsterStepKind::Create)->extra, Bits(180.0f));
    }
    CrtRandom random(1);
    EXPECT_EQ(Find(Resolve(348, Crywolf, random, 100), MonsterStepKind::Write, 0x24), nullptr);
    EXPECT_EQ(MonsterCreationOf(348, Client::Maps::MapId{Lorencia}).kind.address, 0x516e2au);
}

// 0x51443f: one rand() before loading; with r even, Monster72 (0x47), model 0x199 and weapon 0xa25; with r odd,
// Monster73, 0x19a and 0xc17.
TEST(MonsterKindsTest, TheChaosCastleSoldierDrawsOneRandomBeforeLoading)
{
    std::uint32_t even = 0;
    std::uint32_t odd = 0;
    for (std::uint32_t seed = 1; seed < 8; ++seed)
    {
        CrtRandom random(seed);
        CrtRandom copy(seed);
        const std::int32_t r = copy.Next() % 2;
        const auto steps = Resolve(163, 19, random);
        EXPECT_EQ(random.State(), copy.State());
        ASSERT_EQ(steps[0].kind, MonsterStepKind::Random);
        EXPECT_EQ(steps[1].value, 0x47u + static_cast<std::uint32_t>(r));
        EXPECT_EQ(steps[2].value, 0x199u + static_cast<std::uint32_t>(r));
        EXPECT_EQ(steps.back().value, 0u);
        EXPECT_EQ(steps[steps.size() - 2].value, r == 0 ? 0xa25u : 0xc17u);
        (r == 0 ? even : odd) += 1;
    }
    EXPECT_GT(even, 0u);
    EXPECT_GT(odd, 0u);
}

// 0x514358: 224 draws its rand() after the scale and adds it to 10 at +4.
TEST(MonsterKindsTest, TheGuardsmanDrawsAfterItsScale)
{
    CrtRandom random(3);
    CrtRandom copy(3);
    const auto steps = Resolve(224, Lorencia, random);
    const auto draw =
        std::ranges::find_if(steps, [](const MonsterStep& step) { return step.kind == MonsterStepKind::Random; });
    ASSERT_NE(draw, steps.end());
    EXPECT_EQ((draw - 1)->offset, 0xc);
    EXPECT_EQ((draw + 1)->offset, 0x4);
    EXPECT_EQ((draw + 1)->value, 10u + static_cast<std::uint32_t>(copy.Next() % 2));
}

// 0x514818: type 68 (case 0x3a) loads Monster50 (0x612d90(0x31)), which the lab's Data lacks: the original closes when
// loading it (0x612dd6..0x612de1, 09). The load cuts in phase 2.
TEST(MonsterKindsTest, TypeSixtyEightAsksForMonster50)
{
    const auto steps = Resolve(68, Tarkan);
    ASSERT_EQ(steps[0].kind, MonsterStepKind::LoadMonster);
    EXPECT_EQ(steps[0].value, 0x31u);
    EXPECT_EQ(steps[0].address, 0x51481au);
    EXPECT_EQ(Find(steps, MonsterStepKind::Create)->value, 0x183u);
}

// 0x5140c0
TEST(MonsterKindsTest, TheTailLevelsBloodCastleAndClassifiesTheObject)
{
    using Client::Monsters::MonsterTailOf;
    EXPECT_FALSE(MonsterTailOf(0x54, Client::Maps::MapId{DevilSquare}).clearsLevel);
    EXPECT_TRUE(MonsterTailOf(0x54, Client::Maps::MapId{10}).clearsLevel);
    EXPECT_EQ(MonsterTailOf(0x54, Client::Maps::MapId{10}).scaleSteps, 0);
    EXPECT_EQ(MonsterTailOf(0x8f, Client::Maps::MapId{BloodCastle7}).scaleSteps, 2);
    EXPECT_FALSE(MonsterTailOf(0x90, Client::Maps::MapId{BloodCastle7}).clearsLevel);
    EXPECT_FALSE(MonsterTailOf(0x54, Client::Maps::MapId{18}).clearsLevel);
    EXPECT_EQ(MonsterTailOf(200, Client::Maps::MapId{Lorencia}).objectClass, 2);
    EXPECT_EQ(MonsterTailOf(201, Client::Maps::MapId{Lorencia}).objectClass, 4);
    EXPECT_EQ(MonsterTailOf(259, Client::Maps::MapId{Lorencia}).objectClass, 4);
    EXPECT_EQ(MonsterTailOf(260, Client::Maps::MapId{Lorencia}).objectClass, 2);
    EXPECT_EQ(MonsterTailOf(100, Client::Maps::MapId{Lorencia}).objectClass, 8);
    EXPECT_EQ(MonsterTailOf(110, Client::Maps::MapId{Lorencia}).objectClass, 8);
    EXPECT_EQ(MonsterTailOf(111, Client::Maps::MapId{Lorencia}).objectClass, 2);
    EXPECT_EQ(MonsterTailOf(99, Client::Maps::MapId{Lorencia}).objectClass, 2);
    const float expected = static_cast<float>(2.0 * static_cast<double>(0.05f) + 1.25);
    EXPECT_EQ(Client::Monsters::AddTailScale(1.25f, 2), expected);
}
} // namespace
