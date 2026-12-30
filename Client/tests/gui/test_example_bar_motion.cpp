#include "Gui/BarWindows.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleBar.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What moves in the example skin's bar: the ring at a new level and at a part of it, and the life's, the mana's and the
// AG's lines. The clock goes 20 ms a frame.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr int Most = 1000;
constexpr float LineLeft = 60.0f;
constexpr float LineLength = 184.0f;
constexpr float Near = 0.7f;
// All that is drawn only while something moves.
constexpr std::array<std::string_view, 18> MovingArt{
    "circulo-tramo.png",     "circulo-unido.png",      "circulo-luz.png",       "circulo-aro.png",
    "circulo-centro.png",    "borde-luz.png",          "linea-rastro-vida.png", "linea-rastro-veneno.png",
    "linea-rastro-mana.png", "linea-rastro-ag.png",    "linea-punta-vida.png",  "linea-punta-mana.png",
    "linea-punta-ag.png",    "linea-punta-veneno.png", "linea-brillo.png",      "linea-reflejo.png",
    "linea-latido.png",      "linea-halo.png"};

// Where a line ends at `value`.
float EndAt(int value)
{
    return LineLeft + LineLength * static_cast<float>(value) / static_cast<float>(Most);
}

class ExampleBarMotionTest : public testing::Test
{
protected:
    void SetUp() override
    {
        m_documents = std::make_unique<Tests::SkinDocuments>(Xga, Tests::SkinDocuments::FakeLetters, nullptr,
                                                             std::string(Example));
        m_windows = m_documents->OpenWindows<BarWindows>();
        ASSERT_NE(m_windows, nullptr);
        m_view.level = 42;
        m_view.experienceShown = true;
        m_view.experiencePhase = 3;
        m_view.experienceFraction = 0.5f;
        m_view.clock = 9000;
        Lines(Most);
        Draw();
    }

    void TearDown() override
    {
        if (m_documents != nullptr)
            ExpectNoProblem(m_documents->sink);
    }

    void Lines(int value)
    {
        m_view.life.value = value;
        m_view.life.maximum = Most;
        m_view.mana.value = value;
        m_view.mana.maximum = Most;
        m_view.ag = value;
        m_view.agMaximum = Most;
    }

    void Draw()
    {
        const Render::CanvasTransform hud = Tests::HudOf(Xga);
        m_documents->list.ClearCommands();
        for (const Hud::BarLayer layer :
             {Hud::BarLayer::Fondo, Hud::BarLayer::Medidores, Hud::BarLayer::Barra, Hud::BarLayer::Frente})
        {
            m_windows->Show(layer, m_view, hud);
            m_windows->Draw(layer, hud, m_documents->list);
        }
    }

    void Pass(std::uint32_t milliseconds)
    {
        constexpr std::uint32_t Frame = 20;
        for (std::uint32_t gone = 0; gone < milliseconds; gone += Frame)
        {
            m_documents->clock.Advance(std::chrono::milliseconds(Frame));
            m_view.clock += Frame;
            Draw();
        }
    }

    // The pictures of `file` that are seen.
    [[nodiscard]] std::vector<SkinPiece> Seen(std::string_view file) const
    {
        std::vector<SkinPiece> pieces = PiecesOfTheSkins(*m_documents, file, Xga);
        std::erase_if(pieces, [](const SkinPiece& piece) { return piece.color.a <= 0.0f || IsEmpty(piece.seen); });
        return pieces;
    }

    [[nodiscard]] float AlphaOf(std::string_view file) const
    {
        const std::vector<SkinPiece> pieces = Seen(file);
        return pieces.empty() ? 0.0f : pieces.front().color.a;
    }

    void ExpectNothingMoves() const
    {
        for (const std::string_view file : MovingArt)
            EXPECT_TRUE(Seen(file).empty()) << file;
        EXPECT_EQ(Seen("circulo-oro.png").size(), 1u);
    }

    Hud::BarView m_view;
    std::unique_ptr<Tests::SkinDocuments> m_documents;
    std::unique_ptr<BarWindows> m_windows;
};

TEST_F(ExampleBarMotionTest, ToEnterTheWorldMovesNothing)
{
    ExpectNothingMoves();
    Pass(600);
    ExpectNothingMoves();
}

// The ring stays whole and its parts are joined by a light that goes round; a ring opens; the light leaves along the
// panel's edge; and the bar is again as any other.
TEST_F(ExampleBarMotionTest, ANewLevelGoesRoundTheRing)
{
    const std::size_t atRest = m_documents->list.Commands().size();
    ++m_view.level;
    m_view.experiencePhase = 0;
    Pass(20);
    EXPECT_EQ(Seen("circulo-oro.png").size(), 2u) << "whole, over the one that starts again";
    Pass(480);
    EXPECT_GT(AlphaOf("circulo-unido.png"), 0.7f);
    EXPECT_GT(AlphaOf("circulo-luz.png"), 0.9f);
    EXPECT_EQ(AlphaOf("circulo-aro.png"), 0.0f);
    EXPECT_EQ(AlphaOf("borde-luz.png"), 0.0f);

    Pass(700);
    const std::vector<SkinPiece> ring = Seen("circulo-aro.png");
    ASSERT_EQ(ring.size(), 1u);
    EXPECT_GT(ring[0].box.Width(), 46.0f);
    EXPECT_NEAR(MiddleOf(ring[0].box).x, 31.0f, Near);
    EXPECT_NEAR(MiddleOf(ring[0].box).y, 456.0f, Near);
    const std::vector<SkinPiece> light = Seen("borde-luz.png");
    ASSERT_EQ(light.size(), 1u);
    Pass(200);
    ASSERT_EQ(Seen("borde-luz.png").size(), 1u);
    EXPECT_GT(Seen("borde-luz.png")[0].box.left, light[0].box.left + 20.0f);

    Pass(2000);
    ExpectNothingMoves();
    EXPECT_EQ(m_documents->list.Commands().size(), atRest);
}

// The experience goes on past what the level asks for: a light goes round the whole ring until there is a new level.
TEST_F(ExampleBarMotionTest, ALightGoesRoundARingWithMoreThanItAsksFor)
{
    m_view.experiencePhase = 54301;
    m_view.experienceFraction = 0.5f;
    m_view.experiencePercent = 100;
    Pass(1000);
    std::vector<SkinPiece> light = Seen("circulo-luz.png");
    ASSERT_EQ(light.size(), 1u);
    EXPECT_NEAR(MiddleOf(light[0].box).x, 31.0f, Near);
    EXPECT_NEAR(MiddleOf(light[0].box).y, 456.0f, Near);
    const float before = light[0].box.Width();
    Pass(600);
    light = Seen("circulo-luz.png");
    ASSERT_EQ(light.size(), 1u);
    EXPECT_GT(std::abs(light[0].box.Width() - before), 1.0f) << "the picture's square turns";

    ++m_view.level;
    m_view.experiencePhase = 0;
    m_view.experiencePercent = 5;
    Pass(200);
    EXPECT_EQ(Seen("circulo-luz.png").size(), 1u) << "only the new level's";
    Pass(3400);
    ExpectNothingMoves();
}

TEST_F(ExampleBarMotionTest, APartJustDoneLightsUpInItsPlace)
{
    m_view.experiencePhase = 4;
    Pass(200);
    const std::vector<SkinPiece> part = Seen("circulo-tramo.png");
    ASSERT_EQ(part.size(), 1u);
    EXPECT_GT(part[0].color.a, 0.8f);
    EXPECT_NEAR(MiddleOf(part[0].box).x, 31.0f, Near);
    // The picture's square, turned three parts of ten: 108 degrees.
    EXPECT_NEAR(part[0].box.Width(), 42.0f * (0.309f + 0.951f), Near);

    Pass(700);
    ExpectNothingMoves();
}

// A low level's monsters: the next part is done before the light of the last one has gone.
TEST_F(ExampleBarMotionTest, EachPartDoneHasItsOwnLight)
{
    for (int part = 4; part < 8; ++part)
    {
        SCOPED_TRACE(part);
        m_view.experiencePhase = part;
        Pass(200);
        EXPECT_GT(AlphaOf("circulo-tramo.png"), 0.8f);
        Pass(300);
    }
}

TEST_F(ExampleBarMotionTest, WhatIsLostStaysPaleAndGoes)
{
    Lines(400);
    Pass(200);
    for (const auto& [line, lost] :
         {std::pair("linea-vida.png", "linea-rastro-vida.png"), std::pair("linea-mana.png", "linea-rastro-mana.png"),
          std::pair("linea-ag.png", "linea-rastro-ag.png")})
    {
        SCOPED_TRACE(line);
        ASSERT_EQ(Seen(line).size(), 1u);
        EXPECT_NEAR(Seen(line)[0].box.right, EndAt(400), Near);
        ASSERT_EQ(Seen(lost).size(), 1u);
        EXPECT_NEAR(Seen(lost)[0].box.right, EndAt(Most), Near);
        EXPECT_NEAR(Seen(lost)[0].color.a, 0.8f, 0.01f);
        EXPECT_LT(Seen(lost)[0].order, Seen(line)[0].order);
    }
    Pass(800);
    ExpectNothingMoves();
}

// The light goes from before the line's start to past its end, seen only on it, and the end shines.
TEST_F(ExampleBarMotionTest, AGoodRecoveryLightsTheLine)
{
    Lines(300);
    Pass(1000);
    ExpectNothingMoves();
    Lines(800);
    float last = 0.0f;
    for (int moment = 0; moment < 5; ++moment)
    {
        Pass(100);
        SCOPED_TRACE(moment);
        const std::vector<SkinPiece> lights = Seen("linea-brillo.png");
        ASSERT_EQ(lights.size(), 3u) << "the life's, the mana's and the AG's";
        EXPECT_GE(lights[0].seen.left, LineLeft - Near);
        EXPECT_LE(lights[0].seen.right, Seen("linea-vida.png")[0].box.right + Near);
        EXPECT_GT(lights[0].box.left, last);
        last = lights[0].box.left;
    }
    Pass(200);
    const std::vector<SkinPiece> end = Seen("linea-punta-vida.png");
    ASSERT_EQ(end.size(), 1u);
    EXPECT_GT(end[0].color.a, 0.9f);
    EXPECT_NEAR(MiddleOf(end[0].box).x, EndAt(800), Near);
    EXPECT_NEAR(MiddleOf(end[0].box).y, 445.75f, Near);
    EXPECT_EQ(Seen("linea-punta-mana.png").size(), 1u);
    EXPECT_EQ(Seen("linea-punta-ag.png").size(), 1u);
    Pass(700);
    ExpectNothingMoves();
}

TEST_F(ExampleBarMotionTest, ASmallRiseSlidesAlone)
{
    Lines(500);
    Pass(1000);
    Lines(540);
    Pass(100);
    ExpectNothingMoves();
    EXPECT_GT(Seen("linea-vida.png")[0].box.right, EndAt(500) + Near);
    EXPECT_LT(Seen("linea-vida.png")[0].box.right, EndAt(540) - Near);
}

TEST_F(ExampleBarMotionTest, PoisonComesSoftlyAndGleams)
{
    m_view.poisoned = true;
    Pass(180);
    EXPECT_NEAR(AlphaOf("linea-veneno.png"), 0.5f, 0.15f);
    Pass(200);
    EXPECT_EQ(AlphaOf("linea-veneno.png"), 1.0f);

    float brightest = 0.0f;
    int dark = 0;
    for (int frame = 0; frame < 95; ++frame)
    {
        Pass(20);
        brightest = std::max(brightest, AlphaOf("linea-reflejo.png"));
        dark += Seen("linea-reflejo.png").empty() ? 1 : 0;
        for (const SkinPiece& gleam : Seen("linea-reflejo.png"))
        {
            EXPECT_GE(gleam.seen.left, LineLeft - Near);
            EXPECT_LE(gleam.seen.right, EndAt(Most) + Near);
        }
    }
    EXPECT_NEAR(brightest, 0.55f, 0.02f);
    EXPECT_NEAR(dark, 20, 4) << "0.4 seconds of 1.9";

    m_view.poisoned = false;
    Pass(400);
    ExpectNothingMoves();
    EXPECT_EQ(AlphaOf("linea-veneno.png"), 0.0f);
}

// Two beats in the line, in the light around it and in the number, and none of the mana's or the AG's.
TEST_F(ExampleBarMotionTest, APoisonedLineMovesInGreen)
{
    m_view.poisoned = true;
    Lines(300);
    Pass(200);
    EXPECT_EQ(Seen("linea-rastro-veneno.png").size(), 1u);
    EXPECT_TRUE(Seen("linea-rastro-vida.png").empty());
    Pass(800);
    Lines(800);
    Pass(700);
    EXPECT_EQ(Seen("linea-punta-veneno.png").size(), 1u);
    EXPECT_TRUE(Seen("linea-punta-vida.png").empty());
}

TEST_F(ExampleBarMotionTest, AQuarterOfTheLifeBeats)
{
    Lines(250);
    Pass(2000);
    ExpectNothingMoves();

    Lines(200);
    Pass(1100);
    std::vector<float> line;
    std::vector<float> halo;
    for (int frame = 0; frame < 58; ++frame)
    {
        Pass(20);
        line.push_back(AlphaOf("linea-latido.png"));
        halo.push_back(AlphaOf("linea-halo.png"));
    }
    EXPECT_NEAR(std::ranges::max(line), 0.6f, 0.05f);
    EXPECT_NEAR(std::ranges::max(halo), 0.75f, 0.06f);
    int beats = 0;
    for (std::size_t frame = 1; frame + 1 < line.size(); ++frame)
        beats += line[frame] > line[frame - 1] && line[frame] >= line[frame + 1] ? 1 : 0;
    EXPECT_EQ(beats, 2);
    EXPECT_GT(std::ranges::count(line, 0.0f), 20) << "it rests more than half of the time";

    Lines(0);
    Pass(1200);
    ExpectNothingMoves();
}
} // namespace
} // namespace Client::GameGui
