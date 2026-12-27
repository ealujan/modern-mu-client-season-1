#include "Combat/DamageNumberDrawing.h"
#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/SceneId.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/RenderScale.h"
#include "Render/SpriteVertex.h"
#include "scenes/test_game_t16_support.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/DamageDocuments.h"
#include "support/DamageScenes.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_double4x4.hpp>
#include <glm/ext/vector_double2.hpp>
#include <glm/ext/vector_double3.hpp>
#include <glm/ext/vector_double4.hpp>
#include <glm/ext/vector_float2.hpp>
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
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The damage numbers (over the world Tasks 8 and 9): their recording, their view and where the scene draws them.
// data/damage/ was recorded from the ported drawing, which is gone: it is not recorded again.
namespace
{
using Client::Tests::BatchAtTheEntry;
using Client::Tests::DamageInput;
using Client::Tests::DamageQuad;
using Client::Tests::DamageRecord;
using Client::Tests::PoolOf;
using Client::Tests::QuadsTheCardDraws;
using Client::Tests::ViewOfTheRecord;

// A drawn vertex's place, texel and color.
struct DrawnCorner
{
    glm::vec2 position;
    glm::vec2 uv;
    glm::vec4 color;

    friend bool operator==(const DrawnCorner&, const DrawnCorner&) = default;
};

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

// The inputs of a case, without what its quads are.
std::vector<std::string> InputsOf(std::vector<DamageRecord> records)
{
    for (DamageRecord& record : records)
        record.quads.clear();
    return Client::Tests::DamageQuadLines(records);
}

std::vector<DrawnCorner> CornersOf(std::span<const Client::Render::GuiVertex> vertices)
{
    std::vector<DrawnCorner> corners;
    for (const Client::Render::GuiVertex& vertex : vertices)
        corners.push_back({vertex.position, vertex.uv, vertex.color});
    return corners;
}

// The corners the document alone draws for a recorded case.
std::vector<DrawnCorner> CornersOfTheDocument(Client::Tests::DamageDocuments& documents, const DamageRecord& record)
{
    documents.Show(ViewOfTheRecord(record), record.input.pass.viewport);
    std::vector<Client::Render::GuiVertex> vertices;
    for (const Client::Render::GuiDrawCommand& command : documents.skinned.list.Commands())
    {
        const auto mesh = documents.skinned.list.Vertices(command.mesh);
        for (const std::uint32_t index : documents.skinned.list.Indices(command.mesh))
        {
            vertices.push_back(mesh[index]);
            vertices.back().position += command.translation;
        }
    }
    return CornersOf(vertices);
}

// The numbers are one flush of the GUI, after the last model of the scene and before it ends; Kalima's two passes too.
void TheSceneDrawsThemLast(const DamageRecord& played, const DamageRecord& recorded,
                           Client::Tests::DamageDocuments& documents)
{
    SCOPED_TRACE(played.name);
    const std::vector<DrawnCorner> expected = CornersOfTheDocument(documents, recorded);
    EXPECT_EQ(played.frame.flushesInScene, expected.empty() ? 0u : 1u);
    EXPECT_EQ(played.frame.modelsAfterThem, 0u);
    EXPECT_TRUE(CornersOf(played.frame.vertices) == expected)
        << played.frame.vertices.size() << " vertices, not " << expected.size();
    // The scissor does not move a vertex: it is what shows that the scene handed over the world's viewport.
    std::vector<std::optional<Client::Render::GuiScissor>> scissors;
    for (const Client::Render::GuiDrawCommand& command : documents.skinned.list.Commands())
        scissors.push_back(command.scissor);
    EXPECT_TRUE(played.frame.scissors == scissors) << "the scissor";
}

// The recorded cases of a screen, which a scene reaches again and draws.
void CompareTheScreen(Client::Core::PixelSize screen)
{
    std::vector<DamageRecord> recorded = Client::Tests::ReadDamageRecords();
    std::erase_if(recorded, [screen](const DamageRecord& record) { return record.screen != screen; });
    if (screen == Client::Tests::CappedViewportScreen)
        TheCappedViewportCutsADigit(recorded);
    else
        EachStateReachesWhatItIsNamedFor(recorded);
    EachStateDrawsItsOwn(recorded);
    const std::vector<DamageRecord> played = Client::Tests::DrawnDamageStates(screen);
    ASSERT_EQ(played.size(), Client::Tests::DamageStates(screen).size());
    ASSERT_EQ(played.size(), recorded.size());
    EXPECT_EQ(InputsOf(played), InputsOf(recorded));
    EXPECT_EQ(Client::Tests::DamageHandOffLines(played), Client::Tests::DamageHandOffLines(recorded));
    Client::Tests::DamageDocuments documents(screen);
    ASSERT_NE(documents.window, nullptr);
    for (std::size_t at = 0; at < played.size(); ++at)
        TheSceneDrawsThemLast(played[at], recorded[at], documents);
}

constexpr std::array<Client::Core::PixelSize, 3> RecordedScreens{
    Client::Tests::DamageScreens[0], Client::Tests::DamageScreens[1], Client::Tests::CappedViewportScreen};

class DamageSceneTest : public ::testing::TestWithParam<std::size_t>
{
};

TEST_P(DamageSceneTest, TheSceneDrawsTheRecordedNumbersLast)
{
    CompareTheScreen(RecordedScreens[GetParam()]);
}

INSTANTIATE_TEST_SUITE_P(Screens, DamageSceneTest, ::testing::Values(std::size_t{0}, std::size_t{1}, std::size_t{2}),
                         [](const ::testing::TestParamInfo<std::size_t>& param)
                         { return std::format("At{}", RecordedScreens[param.param].width); });

// The view (FillTheDamage) over the recorded inputs.
using Client::Combat::DamageGlyphView;
using Client::Combat::DamageView;
using Client::Kernel::DamageNumberState;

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
        const DamageView view = ViewOfTheRecord(record);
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

// What the model shaders make of a white texel of this color under `fog`: clamped to 0 and 1, carried across the square
// divided by w (llvmpipe's perspective interpolation), then GL_LINEAR fog on eye |z|. The fog is black
// (TheFogOfTheNumbersIsBlack), so it only scales the color.
Client::Render::Color ShaderTint(const DamageRecord& record, const Client::Render::ModelVertex& vertex)
{
    const float overW = 1.0f / (record.input.pass.projection * glm::vec4(vertex.position, 1.0f)).w;
    const auto carried = [overW](float value) { return std::clamp(value, 0.0f, 1.0f) * overW * (1.0f / overW); };
    const auto& fog = record.input.fog;
    const float factor =
        fog ? std::clamp((fog->end - std::abs(vertex.position.z)) / (fog->end - fog->start), 0.0f, 1.0f) : 1.0f;
    return {carried(vertex.color.red) * factor, carried(vertex.color.green) * factor,
            carried(vertex.color.blue) * factor, carried(vertex.color.alpha)};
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
        const DamageView view = ViewOfTheRecord(record);
        const std::vector<DamageQuad> quads = QuadsTheCardDraws(record);
        ASSERT_EQ(view.glyphs.size(), quads.size()) << record.name;
        for (std::size_t at = 0; at < quads.size(); ++at)
            ExpectTheTint(view.glyphs[at].tint, ShaderTint(record, quads[at][0]), record.name);
        if (record.name == "niebla-poca")
            halfFogged = view.glyphs.at(0).tint.red > 0.0f && view.glyphs.at(0).tint.red < 1.0f;
        if (record.name == "niebla-toda")
        {
            // Black, and its alpha is not the fog's to take.
            const Client::Render::Color& tint = view.glyphs.at(0).tint;
            wholeFogged = tint.red == 0.0f && tint.green == 0.0f && tint.blue == 0.0f && tint.alpha > 0.9f;
        }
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
    return ViewOfTheRecord(record);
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
    ExpectTheTint(view.glyphs[0].tint, {1.0f, 0.0f, 0.5f, 1.0f}, "out of range");
}

TEST(DamageViewTest, ANumberBehindTheCameraHasNoGlyph)
{
    std::size_t behind = 0;
    for (const DamageRecord& record : Client::Tests::ReadDamageRecords())
    {
        if (record.name != "detras-de-la-camara")
            continue;
        ++behind;
        EXPECT_EQ(record.quads.size(), 3u); // the ported drawing gave them to the card
        Client::Render::ModelBatch batch = BatchAtTheEntry(record);
        EXPECT_TRUE(ViewOfTheRecord(record, batch).glyphs.empty()) << record.screen.width;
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
        for (const DamageGlyphView& glyph : ViewOfTheRecord(record).glyphs)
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
        static_cast<void>(ViewOfTheRecord(record, batch));
        EXPECT_EQ(batch.State(), record.out.state) << record.name;
        EXPECT_EQ(batch.Fog(), record.input.fog) << record.name;
        EXPECT_EQ(batch.TextureEnv(), record.out.textureEnv) << record.name;
        EXPECT_TRUE(batch.Vertices().empty()) << record.name;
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
