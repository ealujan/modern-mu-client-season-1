#include "Models/Cloth.h"

#include "Crt/CrtRandom.h"
#include "Math/X87.h"
#include "Math/HalfLifeMath.h"
#include "Render/TextureSlot.h"
#include "support/ClothVectors.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

// The cloth of vtable 0x6b8cd8 against the real main.exe code, emulated (tests/vectors/cloth): each step of each
// cloth, particle by particle and bit for bit, the faces, the glow sprites and the rand() it draws.
namespace
{
using Client::Crt::CrtRandom;
using Client::Math::BoneTransform;
using Client::Models::Cloth;
using Client::Models::ClothBlend;
using Client::Models::ClothBody;
using Client::Models::ClothCorner;
using Client::Models::ClothFlare;
using Client::Models::ClothParticle;
using Client::Models::ClothShape;
using Client::Models::ClothWindSource;
using Client::Models::ClothWorld;
using Client::Models::FaceBlendOf;
using Client::Render::TextureSlot;
using Client::Tests::ClothVectorEvent;
using Client::Tests::ClothVectorFrame;
using Client::Tests::ClothVectors;
using Client::Tests::ClothVectorStep;

using Client::Math::Bits;

void ExpectSameBits(const glm::vec3& ours, const glm::vec3& binary, const std::string& where)
{
    for (int k = 0; k < 3; ++k)
    {
        EXPECT_EQ(Bits(ours[k]), Bits(binary[k]))
            << where << " eje " << k << ": " << ours[k] << " contra " << binary[k];
    }
}

ClothVectors Read(const std::string& name)
{
    ClothVectors vectors;
    const auto error = Client::Tests::ReadClothVectors(Client::Tests::ClothVectorsDir() / name, vectors);
    EXPECT_FALSE(error.has_value()) << *error;
    return vectors;
}

ClothBody BodyOf(const ClothVectorFrame& frame)
{
    return ClothBody{.bones = frame.bones, .angles = frame.angles, .scale = frame.scale, .position = frame.origin};
}

// The world's frame before the cloths: the input's globals and the wind walk.
void PrepareTheWorld(ClothWorld& world, const ClothVectorFrame& frame)
{
    if (frame.windBase)
    {
        world.windBase = *frame.windBase;
    }
    if (frame.windZ)
    {
        world.wind.z = *frame.windZ;
    }
    world.logicSteps = frame.counter;
    world.openCounterAccesses = frame.openAccesses;
    for (int walk = 0; walk < frame.windWalks; ++walk)
    {
        Client::Models::WalkTheWind(world);
    }
    EXPECT_EQ(Bits(world.windBase), Bits(frame.windBaseAfterTheWalks)) << "el viento base después del paseo";
}

void ExpectTheStep(const Cloth& cloth, const ClothVectorStep& step, const std::string& where)
{
    ASSERT_EQ(cloth.Particles().size(), step.particles.size()) << where;
    EXPECT_EQ(Bits(cloth.Wind()), Bits(step.wind)) << where << ": el viento";
    for (std::size_t p = 0; p < step.particles.size(); ++p)
    {
        const ClothParticle& ours = cloth.Particles()[p];
        const std::string particle = where + " partícula " + std::to_string(p);
        ExpectSameBits(ours.position, step.particles[p].position, particle + " posición");
        if (step.particles[p].velocity)
        {
            ExpectSameBits(ours.velocity, *step.particles[p].velocity, particle + " velocidad");
        }
        if (step.particles[p].force)
        {
            ExpectSameBits(ours.force, *step.particles[p].force, particle + " fuerza");
        }
        EXPECT_EQ(ours.anchored, step.particles[p].anchored) << particle;
    }
}

std::string NameOf(ClothBlend blend)
{
    switch (blend)
    {
    case ClothBlend::Opaque:
        return "opaque";
    case ClothBlend::Alpha:
        return "alpha";
    case ClothBlend::Additive:
        return "additive";
    case ClothBlend::Previous:
        return "previous";
    }
    return "?";
}

// What a cloth draws, in the order of 0x455930: the glow sprites and both faces.
void ExpectTheDrawing(const Cloth& cloth, const std::vector<ClothVectorEvent>& events, std::size_t& next,
                      const ClothVectorFrame& frame, std::string& previousBlend, const std::string& where)
{
    const bool glows = (cloth.Flags() & Client::Models::ClothGlows) != 0;
    const float glow = Cloth::GlowAt(frame.worldTime);
    if (glows)
    {
        const std::vector<ClothFlare> flares = cloth.Flares(glow);
        for (std::size_t f = 0; f < flares.size(); ++f)
        {
            ASSERT_LT(next, events.size()) << where;
            ASSERT_EQ(events[next].kind, ClothVectorEvent::Kind::Flare) << where << " sprite " << f;
            ExpectSameBits(flares[f].position, events[next].flare.position, where + " sprite");
            EXPECT_EQ(Bits(flares[f].scale), Bits(events[next].flare.scale)) << where << " sprite " << f;
            EXPECT_EQ(Bits(flares[f].light), Bits(events[next].flare.light)) << where << " sprite " << f;
            ++next;
        }
    }
    const glm::vec3 color = glows ? glm::vec3(glow) : frame.color.value_or(glm::vec3(1.0f));
    for (const bool front : {true, false})
    {
        if (!front && !cloth.DrawsTheBack())
        {
            continue;
        }
        ASSERT_LT(next, events.size()) << where;
        ASSERT_EQ(events[next].kind, ClothVectorEvent::Kind::Face) << where << (front ? " adelante" : " atrás");
        const Client::Tests::ClothVectorFace& face = events[next].face;
        const ClothBlend blend = FaceBlendOf(cloth.Flags());
        const std::string name = blend == ClothBlend::Previous ? previousBlend : NameOf(blend);
        EXPECT_EQ(name, face.blend) << where;
        previousBlend = face.blend;
        // 0x620780 binds a negative slot as GL name −slot; the vector stores the bound name.
        const auto slot = static_cast<std::int16_t>((front ? cloth.Front() : cloth.Back()).value);
        EXPECT_EQ(slot < 0 ? -slot : slot, face.texture) << where;
        ExpectSameBits(color, face.color, where + " color");
        const std::vector<ClothCorner> corners = cloth.Corners(front);
        ASSERT_EQ(corners.size(), face.corners.size()) << where;
        // The vector names each vertex by the first particle at its position (two can coincide): positions are
        // compared.
        const auto particles = cloth.Particles();
        for (std::size_t c = 0; c < corners.size(); ++c)
        {
            ExpectSameBits(particles[static_cast<std::size_t>(corners[c].particle)].position,
                           particles[static_cast<std::size_t>(face.corners[c].particle)].position,
                           where + " esquina " + std::to_string(c));
            EXPECT_EQ(Bits(corners[c].uv.x), Bits(face.corners[c].uv.x)) << where << " u " << c;
            EXPECT_EQ(Bits(corners[c].uv.y), Bits(face.corners[c].uv.y)) << where << " v " << c;
        }
        ++next;
    }
}

// The oracle's direct mode: the input's cloths, built on the first frame, each with its five steps and its drawing,
// frame by frame.
void ExpectTheDirectCase(const std::string& name)
{
    const ClothVectors vectors = Read(name);
    ASSERT_FALSE(vectors.direct.empty());
    ClothWorld world{.random = CrtRandom(vectors.randomState)};
    std::vector<Cloth> cloths(vectors.direct.size());
    std::vector<bool> broken(vectors.direct.size(), false);
    std::string previousBlend = "opaque";
    std::int64_t randoms = 0;
    for (std::size_t f = 0; f < vectors.frames.size(); ++f)
    {
        const ClothVectorFrame& frame = vectors.frames[f];
        PrepareTheWorld(world, frame);
        const ClothBody body = BodyOf(frame);
        if (f == 0)
        {
            for (std::size_t c = 0; c < cloths.size(); ++c)
            {
                const Client::Tests::ClothVectorShape& shape = vectors.direct[c];
                cloths[c].Build(ClothShape{.bone = shape.bone,
                                           .anchor = shape.anchor,
                                           .columns = shape.columns,
                                           .rows = shape.rows,
                                           .width = shape.width,
                                           .height = shape.height,
                                           .front = TextureSlot{shape.front},
                                           .back = TextureSlot{shape.back},
                                           .flags = shape.flags},
                                body);
                cloths[c].SetWindBytes(shape.windMinimum, shape.windRange);
                for (const auto& sphere : shape.spheres)
                {
                    cloths[c].AddSphere(sphere.local, sphere.radius, sphere.bone);
                }
            }
        }
        const float dt = frame.dt.value_or(std::bit_cast<float>(0x3ba3d70au));
        const auto fallbackWind = frame.map == 0x37 ? ClothWindSource::Randomized : ClothWindSource::Base;
        std::size_t next = 0;
        for (std::size_t c = 0; c < cloths.size(); ++c)
        {
            if (broken[c])
            {
                continue;
            }
            const std::string where = name + " frame " + std::to_string(f) + " tela " + std::to_string(c);
            bool ok = true;
            for (int iteration = 0; iteration < 5 && ok; ++iteration)
            {
                ok = cloths[c].Step(dt, body, world, fallbackWind);
                ASSERT_LT(next, frame.events.size()) << where;
                ASSERT_EQ(frame.events[next].kind, ClothVectorEvent::Kind::Step) << where;
                const ClothVectorStep& step = frame.events[next].step;
                EXPECT_EQ(step.cloth, static_cast<std::int32_t>(c)) << where;
                EXPECT_EQ(step.iteration, iteration) << where;
                EXPECT_EQ(ok, step.ok) << where << " paso " << iteration;
                ExpectTheStep(cloths[c], step, where + " paso " + std::to_string(iteration));
                ++next;
            }
            if (!ok)
            {
                ASSERT_LT(next, frame.events.size()) << where;
                EXPECT_EQ(frame.events[next].kind, ClothVectorEvent::Kind::Broken) << where;
                ++next;
                broken[c] = true;
                continue;
            }
            ExpectTheDrawing(cloths[c], frame.events, next, frame, previousBlend, where);
        }
        EXPECT_EQ(next, frame.events.size()) << name << " frame " << f << ": eventos de más en el binario";
        randoms += frame.randoms;
        CrtRandom expected(vectors.randomState);
        for (std::int64_t r = 0; r < randoms; ++r)
        {
            static_cast<void>(expected.Next());
        }
        EXPECT_EQ(world.random.State(), expected.State()) << name << " frame " << f << ": los rand() que sacó";
    }
}

// 0x69fd70: the first values from seed 1, those of MSVC's CRT.
TEST(ClothTest, TheRandomIsTheOneOfTheCrt)
{
    CrtRandom random(1);
    EXPECT_EQ(random.Next(), 41);
    EXPECT_EQ(random.Next(), 18467);
    EXPECT_EQ(random.Next(), 6334);
}

// Discard skips the same as repeated Next(), with any count: 0, powers of 2 and the own record's 3848, and a large
// count that goes through every low bit.
TEST(ClothTest, DiscardingIsTheSameAsDrawingOneByOne)
{
    for (const std::uint32_t count : {0u, 1u, 2u, 3u, 64u, 3848u, 46177u, 73189u})
    {
        CrtRandom jumped(0x1234);
        CrtRandom drawn(0x1234);
        jumped.Discard(count);
        for (std::uint32_t i = 0; i < count; ++i)
            static_cast<void>(drawn.Next());
        EXPECT_EQ(jumped.State(), drawn.State()) << count;
    }
}

// The flags 0x50ba30 does not use: 0x100, 0x20000000, 0x2000 and 0x3000 with glow, 0x400 and 0x800, arches 2 and 3
// and the width that does not grow, against the binary.
TEST(ClothTest, TheDirectFlagsMatchTheBinaryStepByStep)
{
    ExpectTheDirectCase("f_direct_flags.txt");
}

// The minimum distances (0.001 and 0.01), the constraint that separates, breaking by the minimum and the null color,
// against the binary.
TEST(ClothTest, TheEdgesMatchTheBinaryStepByStep)
{
    ExpectTheDirectCase("g_direct_edges.txt");
}

// Nonzero object x and y angles: the cos of angle 2 of 0x5fc8f0, which stays in double, enters the grid and the
// anchoring.
TEST(ClothTest, TheObjectAnglesMatchTheBinaryStepByStep)
{
    ExpectTheDirectCase("h_direct_angles.txt");
}

// A spring stretched between 10 and 20 times its length does not tear the cloth: the constraint pulls it back.
TEST(ClothTest, AStretchUnderTwentyTimesIsPulledBack)
{
    ExpectTheDirectCase("i_direct_stretch.txt");
}

template <typename ClothType>
constexpr bool AcceptsAMapId = requires(ClothType& cloth, const ClothBody& body, ClothWorld& world, std::uint8_t map) {
    cloth.Step(0.0f, body, world, map);
} || requires(ClothType& cloth, const ClothBody& body, ClothWorld& world, std::uint8_t map) {
    cloth.Simulate(0.0f, 1, body, world, map);
};

TEST(ClothTest, SimulationTakesAWindDecision)
{
    EXPECT_FALSE(AcceptsAMapId<Cloth>);
}

TEST(ClothTest, RandomizedWindSamplesBeforeTheCounterCloses)
{
    const std::array bones{BoneTransform{1.0f}};
    const ClothBody body{.bones = bones};
    for (const auto openAccesses : {0, 1})
    {
        SCOPED_TRACE(openAccesses);
        Cloth cloth;
        cloth.Build(ClothShape{.width = 20.0f, .height = 20.0f}, body);
        ClothWorld world{.random = CrtRandom(7), .windBase = 0.3f, .openCounterAccesses = openAccesses};

        ASSERT_TRUE(cloth.Step(0.0f, body, world, ClothWindSource::Randomized));

        EXPECT_EQ(Bits(cloth.Wind()), 0x3f1eb852u);
        EXPECT_EQ(world.random.State(), openAccesses == 0 ? 3164688850u : 4029102u);
        EXPECT_EQ(world.openCounterAccesses, openAccesses);
    }
}

TEST(ClothTest, WindBytesTakePrecedenceOverRandomizedWind)
{
    const std::array bones{BoneTransform{1.0f}};
    const ClothBody body{.bones = bones};
    Cloth cloth;
    cloth.Build(ClothShape{.width = 20.0f, .height = 20.0f, .flags = 0x200}, body);
    cloth.SetWindBytes(10, 50);
    ClothWorld world{.random = CrtRandom(7), .windBase = 0.3f};

    ASSERT_TRUE(cloth.Step(0.0f, body, world, ClothWindSource::Randomized));

    EXPECT_EQ(Bits(cloth.Wind()), 0x3e570a3du);
    EXPECT_EQ(world.random.State(), 3164688850u);
}

TEST(ClothTest, AnInvalidGridBoneLeavesWindAndRandomStateAlone)
{
    Cloth cloth;
    const ClothBody body{};
    cloth.Build(ClothShape{.flags = 0x200}, body);
    const glm::vec3 wind{1.0f, 2.0f, 3.0f};
    ClothWorld world{.random = CrtRandom(7), .windBase = 0.3f, .wind = wind};

    ASSERT_TRUE(cloth.Step(0.0f, body, world, ClothWindSource::Randomized));

    EXPECT_EQ(Bits(cloth.Wind()), 0u);
    ExpectSameBits(world.wind, wind, "invalid grid bone");
    EXPECT_EQ(world.random.State(), 7u);
}

TEST(ClothTest, ABrokenVectorFileIsAnError)
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "muret-cloth-roto.txt";
    {
        std::ofstream file(path);
        file << "cloth-vectors 1\nrand abc\n";
    }
    ClothVectors vectors;
    const std::optional<std::string> error = Client::Tests::ReadClothVectors(path, vectors);
    std::filesystem::remove(path);
    ASSERT_TRUE(error.has_value());
    EXPECT_NE(error->find("rand abc"), std::string::npos) << *error;
}

// The base wind walk (0x456b10): 0.001 per rand() % 200 − 100, between −0.2 and 1.
TEST(ClothTest, TheWindBaseWalksBetweenItsLimits)
{
    ClothWorld world;
    world.windBase = 0.995f;
    world.random = CrtRandom(0);
    for (int i = 0; i < 2000; ++i)
    {
        Client::Models::WalkTheWind(world);
        EXPECT_GE(world.windBase, -0.2f);
        EXPECT_LE(world.windBase, 1.0f);
    }
}

// 0x637700 in a logic step: five walks and the counter plus 1, with the 4 rand() of its protection.
TEST(ClothTest, ALogicStepWalksFiveTimesAndCounts)
{
    ClothWorld world{.random = CrtRandom(7)};
    ClothWorld walked{.random = CrtRandom(7)};
    Client::Models::StepTheClothWorld(world);
    for (int i = 0; i < 5; ++i)
    {
        Client::Models::WalkTheWind(walked);
    }
    EXPECT_EQ(world.windBase, walked.windBase);
    EXPECT_EQ(world.logicSteps, 1);
    for (int i = 0; i < 4; ++i)
    {
        static_cast<void>(walked.random.Next());
    }
    EXPECT_EQ(world.random.State(), walked.random.State());
}

// 0x4128e2..0x4128f9: what a close of 0x7d3a0f0 leaves in the variable, the rand() & 0xff of each byte, first lowest.
std::uint32_t BytesOfTheNextFour(CrtRandom random)
{
    std::uint32_t left = 0;
    for (std::uint32_t index = 0; index < 4; ++index)
        left |= (static_cast<std::uint32_t>(random.Next()) & 0xffu) << (8u * index);
    return left;
}

TEST(ClothTest, ClosingTheCounterLeavesTheBytesOfItsFourRands)
{
    ClothWorld world{.random = CrtRandom(7), .logicSteps = 30};
    CrtRandom random(21);
    const std::uint32_t expected = BytesOfTheNextFour(random);

    Client::Models::CloseTheStepCounter(world, random);

    EXPECT_EQ(world.counterLeft, expected);
    EXPECT_EQ(random.State(),
              []
              {
                  CrtRandom four(21);
                  four.Discard(4);
                  return four.State();
              }());
    EXPECT_EQ(Client::Models::ReadTheStepCounterRaw(world), std::bit_cast<std::int32_t>(expected));
    EXPECT_EQ(world.logicSteps, 30);
    EXPECT_EQ(world.random.State(), 7u);
}

// With another access open the close does not encrypt: no rand(), and the variable holds the steps in the clear.
TEST(ClothTest, AnOpenAccessKeepsTheCounterInTheClear)
{
    ClothWorld world{.random = CrtRandom(7), .logicSteps = 30, .openCounterAccesses = 1, .counterLeft = 0x12345678u};
    CrtRandom random(21);

    Client::Models::CloseTheStepCounter(world, random);

    EXPECT_EQ(random.State(), 21u);
    EXPECT_EQ(world.counterLeft, 0x12345678u);
    EXPECT_EQ(Client::Models::ReadTheStepCounterRaw(world), 30);
}

// 0x63815d: the step's close is the last thing it draws, after the five walks.
TEST(ClothTest, ALogicStepLeavesTheBytesOfItsClose)
{
    ClothWorld world{.random = CrtRandom(7), .logicSteps = 29};
    ClothWorld walked{.random = CrtRandom(7)};
    for (int i = 0; i < 5; ++i)
        Client::Models::WalkTheWind(walked);

    Client::Models::StepTheClothWorld(world);

    EXPECT_EQ(world.counterLeft, BytesOfTheNextFour(walked.random));
    EXPECT_EQ(world.logicSteps, 30);
}

// 0x4552a0: the randomized wind samples, then the counter's close leaves its bytes.
TEST(ClothTest, TheWindCenterLeavesTheBytesOfItsClose)
{
    const std::array bones{BoneTransform{1.0f}};
    const ClothBody body{.bones = bones};
    Cloth cloth;
    cloth.Build(ClothShape{.width = 20.0f, .height = 20.0f}, body);
    ClothWorld world{.random = CrtRandom(7), .windBase = 0.3f};

    ASSERT_TRUE(cloth.Step(0.0f, body, world, ClothWindSource::Randomized));

    EXPECT_EQ(world.counterLeft, BytesOfTheNextFour(CrtRandom(4029102u)));
}

// 0x637f91 adds in 32 bits; the counter is still read as signed after the store.
TEST(ClothTest, ALogicStepWrapsTheCounterAt32Bits)
{
    struct Transition
    {
        std::int32_t before;
        std::int32_t after;
    };
    constexpr auto Minimum = std::numeric_limits<std::int32_t>::min();
    constexpr auto Maximum = std::numeric_limits<std::int32_t>::max();
    constexpr std::array Transitions{Transition{Maximum, Minimum}, Transition{-1, 0}, Transition{Minimum, Minimum + 1}};
    for (const std::int32_t openAccesses : std::array<std::int32_t, 2>{0, 1})
    {
        ClothWorld walked{.random = CrtRandom(7)};
        for (int i = 0; i < 5; ++i)
        {
            Client::Models::WalkTheWind(walked);
        }
        if (openAccesses == 0)
        {
            for (int i = 0; i < 4; ++i)
            {
                static_cast<void>(walked.random.Next());
            }
        }
        for (const auto& transition : Transitions)
        {
            SCOPED_TRACE(::testing::Message() << transition.before << ", accesos " << openAccesses);
            ClothWorld world{
                .random = CrtRandom(7), .logicSteps = transition.before, .openCounterAccesses = openAccesses};
            Client::Models::StepTheClothWorld(world);
            EXPECT_EQ(world.logicSteps, transition.after);
            EXPECT_EQ(Bits(world.windBase), Bits(walked.windBase));
            EXPECT_EQ(world.random.State(), walked.random.State());
            EXPECT_EQ(world.openCounterAccesses, openAccesses);
        }
    }
}
} // namespace
