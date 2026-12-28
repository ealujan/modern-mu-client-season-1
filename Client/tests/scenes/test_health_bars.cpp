#include "Ui/HudPrimitives.h"
#include "Render/BlendMode.h"
#include "Ui/FramePaint.h"
#include "Hud/HealthBars.h"
#include "support/GaugeDrawing.h"
#include "support/LabelViewDrawing.h"
#include "support/RecordingTextDrawer.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/QueuedHealthBar.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameProjection.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <vector>

// The health bars of the 0x1a8 (CL9 milestone 2): the queue of 0x42a2b0 and the drawing of 0x42a4d0. The positions are
// made up; the projection leaves the eye at (x, y, 1), so a point goes to (320 − x, 240 + y).
namespace
{
using Client::Kernel::ActorState;
using Client::Kernel::GameProjection;
using Client::Kernel::QueuedHealthBar;
using Client::Render::BlendMode;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Ui::FramePaint;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint16_t LifeStoneType = 0x1a8;

GameProjection FlatProjection()
{
    GameProjection flat;
    flat.view = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    flat.horizontalScale = 1.0f;
    flat.verticalScale = 1.0f;
    flat.centerX = 320;
    flat.centerY = 240;
    flat.screenWidth = 640;
    flat.screenHeight = 480;
    return flat;
}

ActorState Stone(std::uint8_t stage)
{
    ActorState stone;
    stone.type = LifeStoneType;
    stone.byte93 = stage;
    stone.position = {12.5f, -30.0f, 0.1f};
    stone.boundsTop = 70.3f;
    return stone;
}

// What 0x5a6af0 would leave with the arguments 0x42a4d0 passes it for each bar.
std::vector<SpriteVertex> ExpectedGauges(const std::vector<QueuedHealthBar>& bars, const GameProjection& projection)
{
    SpriteBatch sprites;
    sprites.Begin(Screen640);
    for (const QueuedHealthBar& bar : bars)
    {
        const auto point = Client::Kernel::ProjectGamePoint(projection, bar.position);
        EXPECT_TRUE(point.HasValue());
        if (!point.HasValue())
            continue;
        Client::Tests::DrawGauge(sprites, static_cast<float>(point.Value().x - 25),
                                 static_cast<float>(point.Value().y + 12), 50.0f, 2.0f,
                                 static_cast<float>(bar.fill * 10), false, true);
    }
    const std::span<const SpriteVertex> vertices = sprites.Vertices();
    return {vertices.begin(), vertices.end()};
}

// The ports that draw from the views, of which the bars use no text drawer.
Client::Hud::WorldLabelPorts BarLabels(SpriteBatch& sprites, Client::Tests::RecordingTextDrawer& text)
{
    return Client::Tests::DrawnFromTheViews(sprites, text);
}

// 0x42a2b0: only the 0x1a8 with +0x93 below 5, at the end of the queue, with the z above the top of its box (the sum
// in double and the FSTP in float).
TEST(HealthBarsTest, OnlyTheLifeStoneUnderFiveIsQueued)
{
    std::deque<QueuedHealthBar> queue;
    Client::Hud::QueueTheHealthBar(Stone(4), queue);
    Client::Hud::QueueTheHealthBar(Stone(0), queue);
    Client::Hud::QueueTheHealthBar(Stone(5), queue);
    ActorState other = Stone(1);
    other.type = 0x1a7;
    Client::Hud::QueueTheHealthBar(other, queue);

    ASSERT_EQ(queue.size(), 2u);
    const float top = static_cast<float>(static_cast<double>(0.1f) + static_cast<double>(70.3f) + 100.0);
    EXPECT_EQ(queue[0].position, glm::vec3(12.5f, -30.0f, top));
    EXPECT_EQ(queue[0].fill, 4);
    EXPECT_EQ(queue[1].fill, 0);
    EXPECT_NE(top, 0.1f + 70.3f + 100.0f) << "la suma en float da otro valor: el caso no prueba la x87";
}

// 0x42a4d0: the count goes down with each pop_front and the index goes up, so from 1, 2, 3 and 4 it draws 1, 1, 2 and
// 2, the first ones, and leaves the rest in the queue. Each bar: 0x5a6af0(x − 25, y + 12, 50, 2, +0x93 · 10, green,
// clamped).
TEST(HealthBarsTest, EachFrameDrawsTheFirstHalfRoundedUp)
{
    const GameProjection flat = FlatProjection();
    for (const std::size_t queued : {1u, 2u, 3u, 4u})
    {
        SCOPED_TRACE(queued);
        std::deque<QueuedHealthBar> queue;
        std::vector<QueuedHealthBar> bars;
        for (std::size_t i = 0; i < queued; ++i)
        {
            bars.push_back(QueuedHealthBar{.position = {10.0f * static_cast<float>(i), -20.0f, 0.0f},
                                           .fill = static_cast<std::uint8_t>(i + 1)});
            queue.push_back(bars.back());
        }
        SpriteBatch sprites;
        sprites.Begin(Screen640);
        Client::Tests::RecordingTextDrawer text(sprites);
        const Client::Hud::WorldLabelPorts labels = BarLabels(sprites, text);

        FramePaint paint{.color = {0.25f, 0.5f, 0.75f, 0.5f}, .blend = BlendMode::Additive};
        const auto drawn = Client::Hud::ShowTheHealthBars(queue, &flat, sprites, paint, &labels);

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        // 0x5a6af0: what draws next without a color of its own draws in the fill's.
        EXPECT_EQ(paint.color, Client::Ui::GaugeFillColor(false));
        EXPECT_EQ(paint.blend, BlendMode::Opaque);
        const std::size_t shown = (queued + 1) / 2;
        const std::vector<QueuedHealthBar> first(bars.begin(), bars.begin() + static_cast<std::ptrdiff_t>(shown));
        const std::vector<SpriteVertex> expected = ExpectedGauges(first, flat);
        const std::span<const SpriteVertex> vertices = sprites.Vertices();
        ASSERT_EQ(vertices.size(), expected.size());
        for (std::size_t v = 0; v < expected.size(); ++v)
        {
            EXPECT_EQ(vertices[v].x, expected[v].x) << v;
            EXPECT_EQ(vertices[v].y, expected[v].y) << v;
            EXPECT_EQ(vertices[v].color, expected[v].color) << v;
        }
        ASSERT_EQ(queue.size(), queued - shown);
        if (!queue.empty())
        {
            EXPECT_EQ(queue.front().fill, bars[shown].fill);
        }
    }
}

// The bar of the point at (−20, 30) goes to (340 − 25, 270 + 12): the frame of 0x5a6af0 at (315, 282), 54 by 6.
TEST(HealthBarsTest, TheBarHangsUnderThePoint)
{
    const GameProjection flat = FlatProjection();
    std::deque<QueuedHealthBar> queue{QueuedHealthBar{.position = {-20.0f, 30.0f, 0.0f}, .fill = 2}};
    SpriteBatch sprites;
    sprites.Begin(Screen640);
    Client::Tests::RecordingTextDrawer text(sprites);
    const Client::Hud::WorldLabelPorts labels = BarLabels(sprites, text);

    FramePaint paint;
    ASSERT_TRUE(Client::Hud::ShowTheHealthBars(queue, &flat, sprites, paint, &labels).HasValue());

    SpriteBatch expected;
    expected.Begin(Screen640);
    Client::Tests::DrawGauge(expected, 315.0f, 282.0f, 50.0f, 2.0f, 20.0f, false, true);
    ASSERT_EQ(sprites.Vertices().size(), expected.Vertices().size());
    for (std::size_t v = 0; v < expected.Vertices().size(); ++v)
    {
        EXPECT_EQ(sprites.Vertices()[v].x, expected.Vertices()[v].x) << v;
        EXPECT_EQ(sprites.Vertices()[v].y, expected.Vertices()[v].y) << v;
    }
    EXPECT_TRUE(queue.empty());
}

// Without the world pass's projection, a queue with something stops before taking anything out; the empty one does not
// need it.
TEST(HealthBarsTest, WithoutTheProjectionAQueuedBarStops)
{
    SpriteBatch sprites;
    sprites.Begin(Screen640);
    Client::Tests::RecordingTextDrawer text(sprites);
    const Client::Hud::WorldLabelPorts labels = BarLabels(sprites, text);
    std::deque<QueuedHealthBar> empty;
    const Client::Render::Color found{0.25f, 0.5f, 0.75f, 0.5f};
    FramePaint paint{.color = found, .blend = BlendMode::Additive};
    EXPECT_TRUE(Client::Hud::ShowTheHealthBars(empty, nullptr, sprites, paint, &labels).HasValue());
    EXPECT_EQ(paint.color, found);
    EXPECT_EQ(paint.blend, BlendMode::Additive);

    std::deque<QueuedHealthBar> queue{QueuedHealthBar{}, QueuedHealthBar{}};
    const auto drawn = Client::Hud::ShowTheHealthBars(queue, nullptr, sprites, paint, &labels);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x42a529"), std::string::npos) << drawn.Error();
    EXPECT_EQ(queue.size(), 2u);
    EXPECT_TRUE(sprites.Vertices().empty());
}
} // namespace
