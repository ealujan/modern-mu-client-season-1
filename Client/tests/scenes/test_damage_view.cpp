#include "Combat/DamageNumberDrawing.h"
#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/SceneId.h"
#include "Render/Billboard.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/RenderScale.h"
#include "Render/SpriteVertex.h"
#include "scenes/test_game_t16_support.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/DamageScenes.h"
#include "support/GuiParity.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_double4x4.hpp>
#include <glm/ext/vector_double2.hpp>
#include <glm/ext/vector_double3.hpp>
#include <glm/ext/vector_double4.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The damage numbers (over the world Task 8): their recording and their view.
namespace
{
using Client::Tests::DamageInput;
using Client::Tests::DamageQuad;
using Client::Tests::DamageRecord;

constexpr std::string_view QuadsHeader =
    "The damage numbers of each state (support/DamageScenes.h) as DrawDamage of 8f0f3576 drew them, at 1024 x 768,\n"
    "1920 x 1080 and 1280 x 1024 (where the world's viewport is smaller than the screen), rand() seeded with 1 before "
    "each state's first packet. After a \"case\": the draw's pass (GL "
    "viewport\n"
    "and projection), the view of the frame's world pass, the mode, the batch's fog if it had one, the live numbers\n"
    "of the pool (slot, number, size, place, light, timer, rise, speed) and each quad drawn (x y z u v r g b a of its\n"
    "four corners, in eye space: left-bottom, right-bottom, right-top, left-top). Floats are their bits.";
constexpr std::string_view HandOffHeader =
    "The batch around the draw of the numbers of each case of quads.txt. \"in\" is read from the draw's first\n"
    "operation: only its texture, space, depth test and texture env are those of before the draw, which overwrites\n"
    "the rest (\"-\" or the default here). \"out\" is the state of the flush's last range.";

const DamageRecord* Find(const std::vector<DamageRecord>& records, std::string_view name)
{
    const auto found =
        std::ranges::find_if(records, [name](const DamageRecord& record) { return record.name == name; });
    return found == records.end() ? nullptr : &*found;
}

std::vector<std::string> QuadsOf(const DamageRecord& record)
{
    std::vector<std::string> lines = Client::Tests::DamageQuadLines({record});
    std::erase_if(lines, [](const std::string& line) { return !line.starts_with("quad"); });
    return lines;
}

void EachStateDrawsItsOwn(const std::vector<DamageRecord>& records)
{
    std::map<std::vector<std::string>, std::string> seen;
    for (const DamageRecord& record : records)
    {
        const auto twin =
            std::ranges::find(Client::Tests::DamageTwins, record.name, [](const auto& pair) { return pair.first; });
        if (twin != Client::Tests::DamageTwins.end())
        {
            const DamageRecord* original = Find(records, twin->second);
            ASSERT_NE(original, nullptr) << record.name;
            EXPECT_EQ(QuadsOf(record), QuadsOf(*original)) << record.name << " is not a twin of " << twin->second;
            continue;
        }
        const auto [at, added] = seen.try_emplace(QuadsOf(record), record.name);
        EXPECT_TRUE(added) << record.name << " draws as " << at->second;
    }
}

struct Box
{
    double left = 0;
    double top = 0;
    double right = 0;
    double bottom = 0;
};

// Where a quad lands, in the area's pixels with y from the top: the pass's matrices in doubles.
Box BoxOf(const DamageRecord& record, const DamageQuad& quad)
{
    const glm::dmat4 projection(record.input.pass.projection);
    const glm::dvec4 viewport(record.input.pass.viewport);
    const auto pixel = [&](const Client::Render::ModelVertex& vertex)
    {
        const glm::dvec4 clip = projection * glm::dvec4(glm::dvec3(vertex.position), 1.0);
        return glm::dvec2(viewport.x + (clip.x / clip.w + 1.0) * 0.5 * viewport.z,
                          record.screen.height - (viewport.y + (clip.y / clip.w + 1.0) * 0.5 * viewport.w));
    };
    const glm::dvec2 leftBottom = pixel(quad[0]);
    const glm::dvec2 rightTop = pixel(quad[2]);
    // Upright: the other two corners give the same sides.
    EXPECT_EQ(pixel(quad[3]).x, leftBottom.x) << record.name;
    EXPECT_EQ(pixel(quad[1]).y, leftBottom.y) << record.name;
    return {.left = leftBottom.x, .top = rightTop.y, .right = rightTop.x, .bottom = leftBottom.y};
}

// What each state is named for.
void EachStateReachesWhatItIsNamedFor(const std::vector<DamageRecord>& records)
{
    const auto quads = [&records](std::string_view name) { return Find(records, name)->quads.size(); };
    const auto numbers = [&records](std::string_view name) { return Find(records, name)->input.numbers.size(); };
    const auto first = [&records](std::string_view name) { return Find(records, name)->quads.at(0).at(0); };
    EXPECT_EQ(numbers("doble"), 3u);
    EXPECT_EQ(numbers("critico"), 4u);
    EXPECT_TRUE(std::ranges::any_of(Find(records, "doble")->input.numbers,
                                    [](const auto& pooled) { return pooled.number.light.z < 0.0f; }));
    EXPECT_EQ(numbers("cien"), 100u);
    EXPECT_EQ(quads("cien"), 400u);
    EXPECT_EQ(quads("cinco-cifras"), 5u);
    EXPECT_EQ(quads("fallo-blanco"), 1u);
    EXPECT_EQ(quads("sin-numeros"), 0u);
    EXPECT_EQ(first("recien-nacido").color.alpha, 4.0f);
    EXPECT_LT(first("por-morir").color.alpha, 0.05f);
    // Both sides of the alpha test (GL_GREATER 0.25).
    EXPECT_NEAR(first("desvanece-28").color.alpha, 0.64f, 0.001f);
    EXPECT_NEAR(first("desvanece-31").color.alpha, 0.28f, 0.001f);
    EXPECT_NEAR(first("desvanece-32").color.alpha, 0.16f, 0.001f);
    const DamageRecord& cut = *Find(records, "cortado-por-el-borde");
    EXPECT_TRUE(std::ranges::any_of(cut.quads,
                                    [&cut](const DamageQuad& quad)
                                    {
                                        const Box box = BoxOf(cut, quad);
                                        return box.left < 0.0 && box.right > 0.0;
                                    }))
        << "no digit crosses the screen's left side";
    EXPECT_EQ(Find(records, "tamano-15")->input.numbers.at(0).number.scale, 15.0f);
    EXPECT_EQ(Find(records, "tamano-grande")->input.numbers.at(0).number.scale, 20.0f);
    EXPECT_FALSE(Find(records, "niebla-fuera")->input.numbers.empty());
    EXPECT_TRUE(Find(records, "niebla-fuera")->input.fog.has_value());
    EXPECT_FALSE(Find(records, "golpe-0-otro")->input.fog.has_value());
    // Kalima draws them once, in its second pass, over 300: its floor is at 237 or higher.
    EXPECT_EQ(Find(records, "kalima")->input.mode, 2);
    EXPECT_GT(Find(records, "kalima")->input.numbers.at(0).number.position.z, 300.0f);
    for (const DamageRecord& record : records)
        EXPECT_EQ(record.quads.empty(), record.name == "sin-numeros") << record.name;
}

// The world's viewport ends inside the screen, and a digit crosses its top row.
void TheCappedViewportCutsADigit(const std::vector<DamageRecord>& records)
{
    const DamageRecord& record = *Find(records, "cortado-por-arriba");
    const glm::ivec4& viewport = record.input.pass.viewport;
    ASSERT_EQ(viewport, glm::ivec4(0, 0, 1280, 992));
    const double top = record.screen.height - (viewport.y + viewport.w);
    EXPECT_TRUE(std::ranges::any_of(record.quads,
                                    [&record, top](const DamageQuad& quad)
                                    {
                                        const Box box = BoxOf(record, quad);
                                        return box.top < top - 1.0 && box.bottom > top + 1.0;
                                    }))
        << "no digit crosses the viewport's top row";
}

// The files hold every screen, as played together when they are recorded; each case compares its own.
void CompareTheScreen(Client::Core::PixelSize screen)
{
    const std::vector<DamageRecord> played = Client::Tests::DrawnDamageStates(screen);
    ASSERT_EQ(played.size(), Client::Tests::DamageStates(screen).size());
    if (screen == Client::Tests::CappedViewportScreen)
        TheCappedViewportCutsADigit(played);
    else
        EachStateReachesWhatItIsNamedFor(played);
    EachStateDrawsItsOwn(played);
    std::vector<DamageRecord> recorded = Client::Tests::ReadDamageRecords();
    std::erase_if(recorded, [screen](const DamageRecord& record) { return record.screen != screen; });
    EXPECT_EQ(Client::Tests::DamageQuadLines(played), Client::Tests::DamageQuadLines(recorded));
    EXPECT_EQ(Client::Tests::DamageHandOffLines(played), Client::Tests::DamageHandOffLines(recorded));
}

constexpr std::array<Client::Core::PixelSize, 3> RecordedScreens{
    Client::Tests::DamageScreens[0], Client::Tests::DamageScreens[1], Client::Tests::CappedViewportScreen};

void Record()
{
    std::vector<DamageRecord> all;
    for (const Client::Core::PixelSize screen : RecordedScreens)
    {
        for (DamageRecord& record : Client::Tests::DrawnDamageStates(screen))
            all.push_back(std::move(record));
    }
    Client::Tests::WriteLines(Client::Tests::DamageData("quads.txt"), Client::Tests::DamageQuadLines(all), QuadsHeader);
    Client::Tests::WriteLines(Client::Tests::DamageData("handoff.txt"), Client::Tests::DamageHandOffLines(all),
                              HandOffHeader);
    Client::Tests::FailBecauseRecorded(Client::Tests::DamageData("quads.txt"));
}

class DamageRecordingTest : public ::testing::TestWithParam<std::size_t>
{
};

TEST_P(DamageRecordingTest, TheRecordedNumbersAreThePortedOnes)
{
    if (!Client::Tests::RecordingGuiData())
        CompareTheScreen(RecordedScreens[GetParam()]);
    else if (GetParam() == 0)
        Record();
}

INSTANTIATE_TEST_SUITE_P(Screens, DamageRecordingTest,
                         ::testing::Values(std::size_t{0}, std::size_t{1}, std::size_t{2}),
                         [](const ::testing::TestParamInfo<std::size_t>& param)
                         { return std::format("At{}", RecordedScreens[param.param].width); });

// The view (FillTheDamage) over the recorded inputs.
using Client::Combat::DamageGlyphView;
using Client::Combat::DamageView;
using Client::Kernel::DamageNumberState;

constexpr std::size_t PoolSize = 100;

std::vector<DamageNumberState> PoolOf(const DamageInput& input)
{
    std::vector<DamageNumberState> pool(PoolSize);
    for (const Client::Tests::PooledNumber& pooled : input.numbers)
        pool.at(pooled.slot) = pooled.number;
    return pool;
}

// A batch as the draw of the numbers gets it: what it keeps from before ("in"), and a material it overwrites.
Client::Render::ModelBatch BatchAtTheEntry(const DamageRecord& record)
{
    Client::Render::ModelBatch batch;
    batch.Begin(record.input.pass);
    Client::Render::ModelDrawState state = record.in.state;
    state.blend = Client::Render::ModelBlend::Subtractive;
    batch.SetState(state);
    batch.SetFog(record.input.fog);
    batch.SetTextureEnv(record.in.textureEnv);
    return batch;
}

DamageView ViewOf(const DamageRecord& record, Client::Render::ModelBatch& batch)
{
    const std::vector<DamageNumberState> pool = PoolOf(record.input);
    return Client::Combat::FillTheDamage(batch, pool, record.input.mode,
                                         Client::Render::ViewRows(record.input.worldView), record.input.pass,
                                         record.screen);
}

DamageView ViewOf(const DamageRecord& record)
{
    Client::Render::ModelBatch batch = BatchAtTheEntry(record);
    return ViewOf(record, batch);
}

// The quads the card does not clip whole: in front of the near plane and before the far one (a digit's four corners
// have one depth).
std::vector<DamageQuad> QuadsTheCardDraws(const DamageRecord& record)
{
    std::vector<DamageQuad> drawn;
    for (const DamageQuad& quad : record.quads)
    {
        const glm::vec4 clip = record.input.pass.projection * glm::vec4(quad[0].position, 1.0f);
        if (clip.w > 0.0f && std::abs(clip.z) <= clip.w)
            drawn.push_back(quad);
    }
    return drawn;
}

// Where the card puts a quad when the scene is drawn at `percent` of the area, back in the area's pixels: in floats,
// with the viewport scaled as Render::Gpu::ScaledViewportFromGl scales it.
Box BoxAtScale(const DamageRecord& record, const DamageQuad& quad, int percent)
{
    const Client::Core::PixelSize from = record.screen;
    const Client::Core::PixelSize to = Client::Render::ScaledSize(from, percent);
    const glm::ivec4& viewport = record.input.pass.viewport;
    const auto scaled = [](int value, int target, int source)
    { return static_cast<float>(value) * static_cast<float>(target) / static_cast<float>(source); };
    const float x = scaled(viewport.x, to.width, from.width);
    const float y = static_cast<float>(to.height) - scaled(viewport.y + viewport.w, to.height, from.height);
    const float width = scaled(viewport.z, to.width, from.width);
    const float height = scaled(viewport.w, to.height, from.height);
    const auto pixel = [&](const Client::Render::ModelVertex& vertex)
    {
        const glm::vec4 clip = record.input.pass.projection * glm::vec4(vertex.position, 1.0f);
        const float sceneX = (clip.x / clip.w) * (width * 0.5f) + (x + width * 0.5f);
        const float sceneY = -(clip.y / clip.w) * (height * 0.5f) + (y + height * 0.5f);
        return glm::dvec2(static_cast<double>(sceneX) * from.width / to.width,
                          static_cast<double>(sceneY) * from.height / to.height);
    };
    const glm::dvec2 leftBottom = pixel(quad[0]);
    const glm::dvec2 rightTop = pixel(quad[2]);
    return {.left = leftBottom.x, .top = rightTop.y, .right = rightTop.x, .bottom = leftBottom.y};
}

double LargestSide(const DamageGlyphView& glyph, const Box& box)
{
    const double left = glyph.left;
    const double top = glyph.top;
    return std::max({std::abs(left - box.left), std::abs(top - box.top), std::abs(left + glyph.width - box.right),
                     std::abs(top + glyph.height - box.bottom)});
}

std::int32_t DigitOf(const DamageQuad& quad)
{
    // The atlas is 16 digits wide, and the miss word's row starts past its middle.
    constexpr float MissRow = 0.5f;
    return quad[3].uv.y > MissRow ? Client::Combat::MissGlyph : static_cast<std::int32_t>(quad[3].uv.x * 16.0f);
}

// The scales only show that the fill is near what the card computes. At 100 % BoxAtScale has PixelOf's own
// expression and at 50 % halving is exact, so in x both give 0 by construction; only 75 % measures there. A side that
// snaps differently is not yet another pixel: render_parity's test_damage_pixels decides that.
TEST(DamageViewTest, EachGlyphIsWhereTheCardPutsIt)
{
    constexpr double HalfASubpixel = 1.0 / 512.0;
    constexpr std::array Scales{100, 75, 50};
    std::map<std::pair<int, int>, double> largest; // by screen width and render scale
    std::map<int, double> largestExact;
    for (const DamageRecord& record : Client::Tests::ReadDamageRecords())
    {
        const DamageView view = ViewOf(record);
        const std::vector<DamageQuad> quads = QuadsTheCardDraws(record);
        ASSERT_EQ(view.glyphs.size(), quads.size()) << record.name;
        for (std::size_t at = 0; at < quads.size(); ++at)
        {
            const DamageGlyphView& glyph = view.glyphs[at];
            EXPECT_EQ(glyph.digit, DigitOf(quads[at])) << record.name << " glyph " << at;
            double& exact = largestExact[record.screen.width];
            exact = std::max(exact, LargestSide(glyph, BoxOf(record, quads[at])));
            for (const int scale : Scales)
            {
                double& own = largest[{record.screen.width, scale}];
                own = std::max(own, LargestSide(glyph, BoxAtScale(record, quads[at], scale)));
            }
        }
    }
    ASSERT_EQ(largestExact.size(), 3u);
    for (const auto& [width, difference] : largestExact)
    {
        std::cout << "largest difference at " << width << ", the pass's matrices: " << difference << " px\n";
        EXPECT_LE(difference, HalfASubpixel) << width;
    }
    for (const auto& [key, difference] : largest)
    {
        std::cout << "largest difference at " << key.first << ", render scale " << key.second << ": " << difference
                  << " px\n";
        EXPECT_LE(difference, HalfASubpixel) << key.first << " at " << key.second;
    }
}

// What the model shaders make of a white texel of this color under `fog`: clamped to 0 and 1, then GL_LINEAR fog on
// eye |z|. The fog is black (TheFogOfTheNumbersIsBlack), so it only scales the color.
Client::Render::Color ShaderTint(const Client::Render::ModelVertex& vertex,
                                 const std::optional<Client::Render::ModelFog>& fog)
{
    const auto clamped = [](float value) { return std::clamp(value, 0.0f, 1.0f); };
    const float factor = fog ? clamped((fog->end - std::abs(vertex.position.z)) / (fog->end - fog->start)) : 1.0f;
    return {clamped(vertex.color.red) * factor, clamped(vertex.color.green) * factor,
            clamped(vertex.color.blue) * factor, clamped(vertex.color.alpha)};
}

void ExpectTheTint(const Client::Render::Color& drawn, const Client::Render::Color& shader, std::string_view name)
{
    EXPECT_FLOAT_EQ(drawn.red, shader.red) << name;
    EXPECT_FLOAT_EQ(drawn.green, shader.green) << name;
    EXPECT_FLOAT_EQ(drawn.blue, shader.blue) << name;
    EXPECT_FLOAT_EQ(drawn.alpha, shader.alpha) << name;
}

// The shader mixes the fog in after the texture. A black one is a factor on the color, which a tint can carry; a
// colored one would be multiplied by the texel.
TEST(DamageViewTest, TheFogOfTheNumbersIsBlack)
{
    std::size_t fogged = 0;
    for (const DamageRecord& record : Client::Tests::ReadDamageRecords())
    {
        if (!record.input.fog)
            continue;
        ++fogged;
        EXPECT_EQ(record.input.fog->color, glm::vec3(0.0f)) << record.name;
    }
    EXPECT_GT(fogged, 0u);
}

TEST(DamageViewTest, TheTintIsWhatTheShaderDraws)
{
    bool halfFogged = false;
    bool wholeFogged = false;
    for (const DamageRecord& record : Client::Tests::ReadDamageRecords())
    {
        const DamageView view = ViewOf(record);
        const std::vector<DamageQuad> quads = QuadsTheCardDraws(record);
        ASSERT_EQ(view.glyphs.size(), quads.size()) << record.name;
        for (std::size_t at = 0; at < quads.size(); ++at)
            ExpectTheTint(view.glyphs[at].tint, ShaderTint(quads[at][0], record.input.fog), record.name);
        if (record.name == "niebla-poca")
            halfFogged = view.glyphs.at(0).tint.red > 0.0f && view.glyphs.at(0).tint.red < 1.0f;
        if (record.name == "niebla-toda")
            wholeFogged = view.glyphs.at(0).tint == Client::Render::Color{0.0f, 0.0f, 0.0f, 1.0f};
    }
    EXPECT_TRUE(halfFogged);
    EXPECT_TRUE(wholeFogged);
}

// A lone number one unit of size, `depth` units in front of an eye that looks down -z, without a world view.
DamageView ViewOfOne(DamageNumberState number, float depth, std::uint8_t mode = 0,
                     const std::optional<Client::Render::ModelFog>& fog = std::nullopt)
{
    DamageRecord record;
    record.screen = {1024, 768};
    record.input.pass = Client::Render::MakePass3D(record.screen, Client::Render::ViewportRect{},
                                                   Client::Render::Camera3D{.farPlane = 2000.0f});
    record.input.worldView = glm::mat4(1.0f);
    record.input.mode = mode;
    record.input.fog = fog;
    number.position.z = -depth;
    record.input.numbers = {{.slot = 0, .number = number}};
    return ViewOf(record);
}

DamageNumberState OneDigit()
{
    return {.alive = true, .number = 7, .scale = 15.0f, .light = {1.0f, 0.5f, 0.0f}, .speed = 1.0f};
}

TEST(DamageViewTest, ALightAndAnAlphaOutOfRangeAreClamped)
{
    DamageNumberState number = OneDigit();
    number.light = {1.5f, -0.4f, 0.5f};
    number.speed = 10.0f; // alpha 4
    const DamageView view = ViewOfOne(number, 1000.0f);
    ASSERT_EQ(view.glyphs.size(), 1u);
    EXPECT_EQ(view.glyphs[0].tint, (Client::Render::Color{1.0f, 0.0f, 0.5f, 1.0f}));
}

TEST(DamageViewTest, ANumberBehindTheCameraHasNoGlyph)
{
    std::size_t behind = 0;
    for (const DamageRecord& record : Client::Tests::ReadDamageRecords())
    {
        if (record.name != "detras-de-la-camara")
            continue;
        ++behind;
        EXPECT_EQ(record.quads.size(), 3u); // the ported drawing gives them to the card
        Client::Render::ModelBatch batch = BatchAtTheEntry(record);
        EXPECT_TRUE(ViewOf(record, batch).glyphs.empty()) << record.screen.width;
        EXPECT_TRUE(batch.Vertices().empty());
    }
    EXPECT_EQ(behind, 2u);
    // The near plane is at 20 and the far one at 1.4 times the camera's.
    EXPECT_TRUE(ViewOfOne(OneDigit(), 19.0f).glyphs.empty());
    EXPECT_EQ(ViewOfOne(OneDigit(), 21.0f).glyphs.size(), 1u);
    EXPECT_EQ(ViewOfOne(OneDigit(), 2799.0f).glyphs.size(), 1u);
    EXPECT_TRUE(ViewOfOne(OneDigit(), 2801.0f).glyphs.empty());
}

TEST(DamageViewTest, TheModesKeepTheirBands)
{
    // The bands read the number's height in the world: the view takes it 1000 units in front of the eye.
    glm::mat4 away(1.0f);
    away[3] = {0.0f, 0.0f, -1000.0f, 1.0f};
    DamageRecord record;
    record.screen = {1024, 768};
    record.input.pass = Client::Render::MakePass3D(record.screen, Client::Render::ViewportRect{},
                                                   Client::Render::Camera3D{.farPlane = 2000.0f});
    record.input.worldView = away;
    const std::array heights{300.0f, std::nextafter(300.0f, 400.0f), 350.0f, std::nextafter(350.0f, 400.0f)};
    for (std::size_t at = 0; at < heights.size(); ++at)
    {
        DamageNumberState number = OneDigit();
        number.number = static_cast<std::int32_t>(at);
        number.position.z = heights[at];
        record.input.numbers.push_back({.slot = at, .number = number});
    }
    const auto digits = [&record](std::uint8_t mode)
    {
        record.input.mode = mode;
        std::vector<std::int32_t> drawn;
        for (const DamageGlyphView& glyph : ViewOf(record).glyphs)
            drawn.push_back(glyph.digit);
        return drawn;
    };
    EXPECT_EQ(digits(0), (std::vector<std::int32_t>{0, 1, 2, 3}));
    EXPECT_EQ(digits(1), (std::vector<std::int32_t>{0, 1, 2}));
    EXPECT_EQ(digits(2), (std::vector<std::int32_t>{1, 2, 3}));
}

TEST(DamageViewTest, TheBatchKeepsThePortedState)
{
    for (const DamageRecord& record : Client::Tests::ReadDamageRecords())
    {
        Client::Render::ModelBatch batch = BatchAtTheEntry(record);
        static_cast<void>(ViewOf(record, batch));
        EXPECT_EQ(batch.State(), record.out.state) << record.name;
        EXPECT_EQ(batch.Fog(), record.input.fog) << record.name;
        EXPECT_EQ(batch.TextureEnv(), record.out.textureEnv) << record.name;
        EXPECT_TRUE(batch.Vertices().empty()) << record.name;
        // And the ported drawing over the same inputs: the same state, and the recorded quads.
        Client::Render::ModelBatch ported = BatchAtTheEntry(record);
        const std::vector<DamageNumberState> pool = PoolOf(record.input);
        ASSERT_TRUE(Client::Combat::DrawDamage(ported, pool, record.input.mode,
                                               Client::Render::ViewRows(record.input.worldView))
                        .HasValue());
        EXPECT_EQ(ported.State(), batch.State()) << record.name;
        ASSERT_EQ(ported.Vertices().size(), record.quads.size() * 6) << record.name;
        DamageRecord drawn = record;
        for (std::size_t at = 0; at < drawn.quads.size(); ++at)
        {
            const auto* corner = &ported.Vertices()[at * 6];
            drawn.quads[at] = {corner[0], corner[1], corner[2], corner[5]};
        }
        EXPECT_EQ(QuadsOf(drawn), QuadsOf(record)) << record.name;
    }
}

// Enters the game, is hit and goes back to the selection, through the scenes.
class DamageSelectionTest : public Client::Tests::T16::SceneTest
{
protected:
    [[nodiscard]] std::size_t LiveNumbers()
    {
        return static_cast<std::size_t>(std::ranges::count_if(m_world->DrawTail().damage, &DamageNumberState::alive));
    }
};

TEST_F(DamageSelectionTest, TheSelectionNeverHasANumber)
{
    constexpr int SelectionFrames = 5;
    ASSERT_NO_FATAL_FAILURE(OpenManagedScene());
    HideTheSiegePanel();
    Step();
    ASSERT_NO_FATAL_FAILURE(DrawCompleteFrame());
    const std::uint16_t key = Hero().key;
    Receive(Client::Tests::Bytes(
        {0xc1, 8, 0xd7, static_cast<std::uint8_t>(key >> 8), static_cast<std::uint8_t>(key & 0xff), 0, 30, 0}));
    Step();
    ASSERT_NO_FATAL_FAILURE(DrawCompleteFrame());
    ASSERT_EQ(LiveNumbers(), 1u);
    Receive(Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 1}));
    Step();
    ASSERT_EQ(m_manager->Current(), Client::Kernel::SceneId::CharacterSelect);
    Client::Tests::CharacterEntryFields entry{.slot = 0, .level = 400};
    entry.equipment[4] = 3; // no pet
    Receive(Client::Tests::CharacterListBytes({entry}), false);
    for (int frame = 0; frame < SelectionFrames; ++frame)
    {
        Step();
        ASSERT_NO_FATAL_FAILURE(DrawCompleteFrame());
        EXPECT_EQ(LiveNumbers(), 0u) << "frame " << frame;
    }
}
} // namespace
