#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/CursorWindow.h"
#include "Input/InputState.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Ui/CursorView.h"
#include "Ui/GameCursor.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "support/CursorDocuments.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/UiInput.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The example skin's cursor: a picture of the skin's sheet for each kind, whose point is on the mouse. The tests read
// the pixels that the document draws, at three sizes of screen.
namespace Client::GameGui
{
namespace
{
constexpr std::array<Core::PixelSize, 3> Screens{{{1024, 768}, {1920, 1080}, {2560, 1440}}};
constexpr std::size_t KindCount = static_cast<std::size_t>(Ui::CursorKind::RepairUpright) + 1;
constexpr std::int32_t TalkFrames = 6;
constexpr Ui::Point Middle{320, 240};
constexpr std::size_t Channels = 4;
constexpr int Solid = 128;
// RmlUi draws a picture on whole pixels.
constexpr float HalfAPixelMore = 0.51f;

// The kinds whose art has a point that shows where the click goes; the others are a hammer that swings about it.
constexpr std::array PointingKinds{
    Ui::CursorKind::Normal,      Ui::CursorKind::Pressed,  Ui::CursorKind::DoNotMove, Ui::CursorKind::PickUp,
    Ui::CursorKind::Talk,        Ui::CursorKind::Lean,     Ui::CursorKind::Sit,       Ui::CursorKind::Attack,
    Ui::CursorKind::SiegeAttack, Ui::CursorKind::Commands,
};

float PixelsAUnitX(Core::PixelSize screen)
{
    return static_cast<float>(screen.width) / static_cast<float>(Render::ReferenceWidth);
}

float PixelsAUnitY(Core::PixelSize screen)
{
    return static_cast<float>(screen.height) / static_cast<float>(Render::ReferenceHeight);
}

// The pixel of the screen that the game takes the mouse for.
glm::vec2 PixelOf(Ui::Point mouse, Core::PixelSize screen)
{
    return {static_cast<float>(mouse.x) * PixelsAUnitX(screen), static_cast<float>(mouse.y) * PixelsAUnitY(screen)};
}

// The view as the game fills it with its mouse at `mouse`: with the two repair kinds that swing (0x5ac6d4) the corner
// is the original quad's centre.
Ui::CursorView ViewAt(Ui::CursorKind kind, Ui::Point mouse, Core::PixelSize screen, std::int32_t talkFrame = 0)
{
    const float wide = Ui::CursorWidthScale(screen);
    Ui::CursorView view = Ui::CursorViewAt(kind, mouse, wide);
    view.talkFrame = talkFrame;
    if (kind == Ui::CursorKind::RepairTurned || kind == Ui::CursorKind::RepairUpright)
    {
        const bool turned = kind == Ui::CursorKind::RepairTurned;
        view.left = static_cast<float>(mouse.x) + (turned ? 5.0f : 10.0f) * wide;
        view.top = static_cast<float>(mouse.y) + (turned ? 18.0f : 10.0f);
    }
    return view;
}

struct NamedView
{
    std::string name;
    Ui::CursorView view;
};

// Every kind, the talk's with its six frames.
std::vector<NamedView> EveryView(Core::PixelSize screen, Ui::Point mouse = Middle)
{
    std::vector<NamedView> views;
    for (std::size_t index = 0; index < KindCount; ++index)
    {
        const auto kind = static_cast<Ui::CursorKind>(index);
        const std::int32_t frames = kind == Ui::CursorKind::Talk ? TalkFrames : 1;
        for (std::int32_t frame = 0; frame < frames; ++frame)
            views.push_back({std::format("{} {}", KindOf(kind), frame), ViewAt(kind, mouse, screen, frame)});
    }
    return views;
}

// What the document drew: where, in pixels of the screen, and the part of the sheet.
struct DrawnCursor
{
    Box box{};
    Box part{};
    Render::GuiMeshId mesh{};
    Data::Textures::Texture sheet{};

    // The sheet's texel under the pixel at `at`, its four channels, or none outside the picture.
    [[nodiscard]] std::optional<std::array<int, Channels>> At(glm::vec2 at) const
    {
        if (at.x < box.left || at.x >= box.right || at.y < box.top || at.y >= box.bottom)
            return std::nullopt;
        const float u = part.left + (at.x - box.left) / box.Width() * part.Width();
        const float v = part.top + (at.y - box.top) / box.Height() * part.Height();
        const auto column = static_cast<std::size_t>(u * static_cast<float>(sheet.width));
        const auto row = static_cast<std::size_t>(v * static_cast<float>(sheet.height));
        const std::size_t first = (row * static_cast<std::size_t>(sheet.width) + column) * Channels;
        std::array<int, Channels> texel{};
        for (std::size_t channel = 0; channel < Channels; ++channel)
            texel[channel] = sheet.pixels.at(first + channel);
        return texel;
    }

    [[nodiscard]] bool SolidAt(glm::vec2 at) const
    {
        const auto texel = At(at);
        return texel.has_value() && texel->back() >= Solid;
    }

    // The box of its solid pixels: without the shadow and the glow.
    [[nodiscard]] Box SolidBox() const
    {
        Box solid{box.right, box.bottom, box.left, box.top};
        for (float y = box.top + 0.5f; y < box.bottom; ++y)
        {
            for (float x = box.left + 0.5f; x < box.right; ++x)
            {
                if (SolidAt({x, y}))
                    solid = {std::min(solid.left, x), std::min(solid.top, y), std::max(solid.right, x),
                             std::max(solid.bottom, y)};
            }
        }
        return solid;
    }
};

class ExampleCursorTest : public ::testing::TestWithParam<Core::PixelSize>
{
protected:
    void SetUp() override
    {
        m_documents.emplace(GetParam(), nullptr, std::string(Example));
        ASSERT_NE(m_documents->cursor, nullptr);
    }

    [[nodiscard]] static Core::PixelSize Screen()
    {
        return GetParam();
    }

    [[nodiscard]] Tests::CursorDocuments& Documents()
    {
        return *m_documents;
    }

    // The one picture of `view`.
    [[nodiscard]] DrawnCursor Draw(const Ui::CursorView& view)
    {
        m_documents->Draw(view, Screen());
        const std::vector<Tests::GuiPiece> pieces = Tests::PiecesOf(m_documents->skinned.list);
        EXPECT_EQ(pieces.size(), 1u);
        if (pieces.size() != 1 || pieces.front().vertices.empty() || !pieces.front().command.texture.has_value())
        {
            ADD_FAILURE() << "no picture";
            return {};
        }
        const Tests::GuiPiece& piece = pieces.front();
        DrawnCursor drawn{.mesh = piece.command.mesh};
        glm::vec2 least = piece.vertices.front().position;
        glm::vec2 most = least;
        glm::vec2 first = piece.vertices.front().uv;
        glm::vec2 last = first;
        for (const Render::GuiVertex& vertex : piece.vertices)
        {
            least = glm::min(least, vertex.position);
            most = glm::max(most, vertex.position);
            first = glm::min(first, vertex.uv);
            last = glm::max(last, vertex.uv);
        }
        const glm::vec2 at = piece.command.translation;
        drawn.box = {least.x + at.x, least.y + at.y, most.x + at.x, most.y + at.y};
        drawn.part = {first.x, first.y, last.x, last.y};
        if (const auto uploaded = m_documents->skinned.store.Find(*piece.command.texture))
            drawn.sheet = uploaded->texture;
        EXPECT_FALSE(drawn.sheet.pixels.empty());
        return drawn;
    }

private:
    std::optional<Tests::CursorDocuments> m_documents;
};

// How many pixels of the two pictures, laid on each other by their boxes' corners, are clearly apart.
std::size_t PixelsApart(const DrawnCursor& one, const DrawnCursor& other)
{
    constexpr int ClearlyApart = 40;
    std::size_t apart = 0;
    for (float y = 0.5f; y < one.box.Height(); ++y)
    {
        for (float x = 0.5f; x < one.box.Width(); ++x)
        {
            const auto first = one.At({one.box.left + x, one.box.top + y});
            const auto second = other.At({other.box.left + x, other.box.top + y});
            if (!first.has_value() || !second.has_value())
                continue;
            int most = 0;
            for (std::size_t channel = 0; channel < Channels; ++channel)
                most = std::max(most, std::abs((*first)[channel] - (*second)[channel]));
            apart += most > ClearlyApart ? 1 : 0;
        }
    }
    return apart;
}

TEST_P(ExampleCursorTest, EveryKindIsDrawnWithTheExamplesFilesAlone)
{
    constexpr std::array<std::string_view, 1> Files{"cursor"};
    const std::vector<Data::Textures::Texture> art = ExampleArt();
    for (const NamedView& one : EveryView(Screen()))
    {
        SCOPED_TRACE(one.name);
        EXPECT_TRUE(IsOneOf(art, Draw(one.view).sheet));
    }
    ExpectTheExamplesOwnFiles(*Documents().skinned.host, Files);
    Tests::ExpectNoWarning(Documents().skinned.sink);
}

// Told apart in one glance: a kind changes a good part of its picture, and a frame of the talk its beads.
TEST_P(ExampleCursorTest, EachKindAndEachFrameDrawsSomethingOfItsOwn)
{
    // Of the original's art, 24 units square.
    constexpr float KindShare = 0.08f;
    constexpr float FrameShare = 0.01f;
    const float art = 24.0f * PixelsAUnitY(Screen()) * 24.0f * PixelsAUnitY(Screen());
    std::vector<NamedView> views = EveryView(Screen());
    std::vector<DrawnCursor> drawn;
    for (const NamedView& one : views)
        drawn.push_back(Draw(one.view));
    for (std::size_t one = 0; one < drawn.size(); ++one)
    {
        for (std::size_t other = one + 1; other < drawn.size(); ++other)
        {
            const bool frames = views[one].view.kind == views[other].view.kind;
            EXPECT_GT(static_cast<float>(PixelsApart(drawn[one], drawn[other])),
                      (frames ? FrameShare : KindShare) * art)
                << views[one].name << " and " << views[other].name;
        }
    }
}

// The click goes where the game reads the mouse, so the art's point is on that pixel at any size, and nothing solid is
// over it or to its left.
TEST_P(ExampleCursorTest, ThePointIsOnTheMouse)
{
    // In units: the art starts at once inside the point, and its dark contour ends at once beyond it.
    constexpr float Within = 0.4f;
    constexpr float Beyond = 0.9f;
    const float unit = PixelsAUnitY(Screen());
    for (const Ui::Point mouse : {Middle, Ui::Point{101, 77}, Ui::Point{0, 0}, Ui::Point{639, 479}})
    {
        const glm::vec2 point = PixelOf(mouse, Screen());
        for (const Ui::CursorKind kind : PointingKinds)
        {
            SCOPED_TRACE(std::format("{} at {}, {}", KindOf(kind), mouse.x, mouse.y));
            const DrawnCursor drawn = Draw(ViewAt(kind, mouse, Screen()));
            EXPECT_TRUE(drawn.SolidAt(point + glm::vec2(Within * unit)));
            for (float up = Beyond * unit; point.y - up > drawn.box.top; ++up)
            {
                for (float left = Beyond * unit; point.x - left > drawn.box.left; ++left)
                    ASSERT_FALSE(drawn.SolidAt(point - glm::vec2(left, up))) << left << ", " << up;
            }
        }
    }
}

// The hammer's hot face is on the point at rest and at the blow, and away from it in between.
TEST_P(ExampleCursorTest, TheHammerStrikesOnTheMouse)
{
    const float unit = PixelsAUnitY(Screen());
    const glm::vec2 inside = PixelOf(Middle, Screen()) + glm::vec2(0.8f * unit, 0.0f);

    EXPECT_TRUE(Draw(ViewAt(Ui::CursorKind::Repair, Middle, Screen())).SolidAt(inside));
    EXPECT_TRUE(Draw(ViewAt(Ui::CursorKind::RepairTurned, Middle, Screen())).SolidAt(inside));
    EXPECT_FALSE(Draw(ViewAt(Ui::CursorKind::RepairUpright, Middle, Screen())).SolidAt(inside));
}

// The picture is square on any screen, and what is solid in it no larger than the original's 24 units.
TEST_P(ExampleCursorTest, NoKindIsLargerThanTheOriginals)
{
    const float most = 24.0f * PixelsAUnitY(Screen());
    for (const NamedView& one : EveryView(Screen()))
    {
        SCOPED_TRACE(one.name);
        const DrawnCursor drawn = Draw(one.view);
        EXPECT_NEAR(drawn.box.Width(), drawn.box.Height(), 0.01f);
        const Box solid = drawn.SolidBox();
        EXPECT_LE(solid.Width(), most) << ::testing::PrintToString(solid);
        EXPECT_LE(solid.Height(), most) << ::testing::PrintToString(solid);
    }
}

// The login and the selection have two: the blade, and the blade with its ember lit while the button is down.
TEST_P(ExampleCursorTest, TheFrontEndsTwoKindsAreTheGames)
{
    Input::InputState input;
    const glm::vec2 pixel = PixelOf(Middle, Screen());
    Tests::MoveMouse(input, static_cast<int>(pixel.x), static_cast<int>(pixel.y));
    const DrawnCursor atRest = Draw(Ui::FrontEndCursorOf(input, Screen()));
    Tests::PressLeft(input);
    const DrawnCursor down = Draw(Ui::FrontEndCursorOf(input, Screen()));

    EXPECT_EQ(PixelsApart(atRest, Draw(ViewAt(Ui::CursorKind::Normal, Middle, Screen()))), 0u);
    EXPECT_EQ(PixelsApart(down, Draw(ViewAt(Ui::CursorKind::Pressed, Middle, Screen()))), 0u);
    EXPECT_GT(PixelsApart(atRest, down), 0u);
}

// In the frame the mouse moves the picture is already there, and the same one: only its place changes.
TEST_P(ExampleCursorTest, ItFollowsTheMouseAndIsNotMadeAgain)
{
    const float unit = PixelsAUnitY(Screen());
    for (std::size_t index = 0; index < KindCount; ++index)
    {
        const auto kind = static_cast<Ui::CursorKind>(index);
        SCOPED_TRACE(KindOf(kind));
        const DrawnCursor before = Draw(ViewAt(kind, Middle, Screen()));
        const glm::vec2 from = glm::vec2(before.box.left, before.box.top) - PixelOf(Middle, Screen());
        for (int step = 1; step < 12; ++step)
        {
            const Ui::Point mouse{Middle.x + step * 7, Middle.y - step * 5};
            const DrawnCursor after = Draw(ViewAt(kind, mouse, Screen()));
            EXPECT_EQ(after.mesh, before.mesh);
            const glm::vec2 at = glm::vec2(after.box.left, after.box.top) - PixelOf(mouse, Screen());
            EXPECT_NEAR(at.x, from.x, 2.0f * HalfAPixelMore);
            EXPECT_NEAR(at.y, from.y, 2.0f * HalfAPixelMore);
            EXPECT_LT(std::abs(at.x), 8.0f * unit);
        }
    }
}

// The original's cursor is one draw of one quad, and so is this one.
TEST_P(ExampleCursorTest, ItIsOneQuad)
{
    for (const NamedView& one : EveryView(Screen()))
    {
        SCOPED_TRACE(one.name);
        Documents().Draw(one.view, Screen());
        const std::vector<Tests::GuiPiece> pieces = Tests::PiecesOf(Documents().skinned.list);
        ASSERT_EQ(pieces.size(), 1u);
        EXPECT_EQ(pieces.front().vertices.size(), 4u);
    }
}

INSTANTIATE_TEST_SUITE_P(Screens, ExampleCursorTest, ::testing::ValuesIn(Screens),
                         [](const ::testing::TestParamInfo<Core::PixelSize>& screen)
                         { return std::format("At{}", screen.param.width); });
} // namespace
} // namespace Client::GameGui
