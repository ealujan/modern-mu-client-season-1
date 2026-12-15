#include "Social/DuelDrawing.h"

#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Social/DuelView.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/ViewText.h"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace Client::Social
{
namespace
{
using Math::F32;
using Render::BlendMode;
using Render::Text::FontKind;
using Ui::WindowDrawing::Quad;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// 0x5a6cf9..0x5a6dbd: the band (glColor4f(0, 0, 0, 0.5)) and its frame (glColor4f(0.65, 0.53, 0.34, 1)), from
// center ∓ 150 (0x6b87ac) at y 20, 300 × 40.
constexpr Render::Color ScoreBand{0.0f, 0.0f, 0.0f, 0.5f};
constexpr Render::Color ScoreFrame{0.65f, 0.53f, 0.34f, 1.0f};
constexpr float ScoreHalfWidth = 150.0f;
constexpr float ScoreTop = 20.0f;
constexpr float ScoreBottom = 60.0f;
constexpr float ScoreWidth = 300.0f;
constexpr float ScoreHeight = 40.0f;
constexpr float ScoreLine = 1.0f;
// 0x5a6e25..0x5a6fa8: the x's from the center: 79 (0x6ba450), 80 (0x6b9ffc) and 81 (0x6ba44c).
constexpr std::int32_t ShadowNear = 79;
constexpr std::int32_t NameOffset = 80;
constexpr std::int32_t ShadowFar = 81;
constexpr std::int32_t NameShadowTop = 0x1f;
constexpr std::int32_t NameTop = 0x1e;
constexpr std::int32_t PointsTop = 0x30;
// 0x6c9284.
constexpr std::string_view VersusText = "vs";

// 0x5f3807..0x5f38cb: the box, Message_box2 (0xfc) at top and bottom, 5 high, and Message_box1 (0xfb) four times 40,
// from y 110 (0x6ba184) + 5, at x 213, 213 wide, with du 0.83203125 and dv 0.625.
constexpr std::uint16_t BoxEdgeSlot = 0xfc;
constexpr std::uint16_t BoxMiddleSlot = 0xfb;
constexpr float BoxLeft = 213.0f;
constexpr float BoxWidth = 213.0f;
constexpr double BoxTop = 110.0;
constexpr float BoxEdgeHeight = 5.0f;
constexpr float BoxMiddleHeight = 40.0f;
constexpr std::int32_t BoxMiddleRows = 4;
constexpr float BoxDu = 0.83203125f;
constexpr float BoxDv = 0.625f;
// 0x5f38ce..0x5f3915: Interface\DuelWindow.jpg (0x650) added, 128 × 128 at (256, 120).
constexpr std::uint16_t DuelImageSlot = 0x650;
constexpr float DuelImageLeft = 256.0f;
constexpr float DuelImageTop = 120.0f;
constexpr float DuelImageSize = 128.0f;
// 0x5f3922..0x5f3a2e: ok.jpg and ok2.jpg (0xf1 and 0xf2) at (237, 250) and cancel.jpg and cancel2.jpg (0xf3 and 0xf4)
// at (332, 250), 70 × 21 with du 0.546875 and dv 0.65625; the second with the mouse over it.
constexpr std::uint16_t YesSlot = 0xf1;
constexpr std::uint16_t YesHoverSlot = 0xf2;
constexpr std::uint16_t NoSlot = 0xf3;
constexpr std::uint16_t NoHoverSlot = 0xf4;
constexpr float YesX = 237.0f;
constexpr float NoX = 332.0f;
constexpr float ButtonY = 250.0f;
constexpr float ButtonWidth = 70.0f;
constexpr float ButtonHeight = 21.0f;
constexpr float ButtonDu = 0.546875f;
constexpr float ButtonDv = 0.65625f;
// 0x5f3a55..0x5f3b26: the texts, with their shadow one point down and right.
constexpr std::int32_t ShadowX = 0x140;
constexpr std::int32_t TextX = 0x13f;
constexpr std::int32_t RequestNameTop = 0x8c;
constexpr std::int32_t FirstLineTop = 0xb4;
constexpr std::int32_t SecondLineTop = 0xc8;

// The color the text goes out in: the DC's text color with the background at 0.
Render::Text::TextColors Colored(Render::PackedColor text)
{
    return Render::Text::TextColors{.text = text};
}

void DrawTheBand(float middle, Render::SpriteBatch& sprites)
{
    const float left = F32(static_cast<double>(middle) - ScoreHalfWidth);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(ScoreBand);
    sprites.ColorQuad(left, ScoreTop, ScoreWidth, ScoreHeight);
    sprites.SetColor(ScoreFrame);
    sprites.ColorQuad(left, ScoreTop, ScoreWidth, ScoreLine);
    sprites.ColorQuad(left, ScoreBottom, ScoreWidth, ScoreLine);
    sprites.ColorQuad(left, ScoreTop, ScoreLine, ScoreHeight);
    sprites.ColorQuad(F32(static_cast<double>(middle) + ScoreHalfWidth), ScoreTop, ScoreLine, ScoreHeight);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
}

void DrawTheBox(Render::SpriteBatch& sprites)
{
    Quad(sprites, BoxEdgeSlot, BoxLeft, F32(BoxTop), BoxWidth, BoxEdgeHeight, BoxDu, BoxDv);
    std::int32_t row = 5;
    for (std::int32_t at = 0; at < BoxMiddleRows; ++at)
    {
        Quad(sprites, BoxMiddleSlot, BoxLeft, F32(static_cast<double>(row) + BoxTop), BoxWidth, BoxMiddleHeight, BoxDu,
             BoxDv);
        row += static_cast<std::int32_t>(BoxMiddleHeight);
    }
    Quad(sprites, BoxEdgeSlot, BoxLeft, F32(static_cast<double>(row) + BoxTop), BoxWidth, BoxEdgeHeight, BoxDu, BoxDv);
}
} // namespace

void DrawTheDuelScoreView(const DuelScoreView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.shown)
        return;
    DrawTheBand(view.center, sprites);
    const auto middle = static_cast<std::int32_t>(view.center);
    const auto centered =
        [&](std::int32_t from, std::int32_t top, std::string_view utf8, FontKind font, Render::PackedColor color)
    { Ui::ViewText::DrawCentered(text, sprites.Screen(), middle + from, top, utf8, font, Colored(color)); };
    const std::string ownPoints = std::format("{}", view.heroScore);
    const std::string rivalPoints = std::format("{}", view.rivalScore);
    centered(-ShadowNear, NameShadowTop, view.heroName, FontKind::BigBold, DuelText::Shadow);
    centered(-NameOffset, NameTop, view.heroName, FontKind::BigBold, DuelText::Hero);
    centered(0, NameTop, VersusText, FontKind::BigBold, DuelText::Versus);
    centered(ShadowFar, NameShadowTop, view.rivalName, FontKind::BigBold, DuelText::Shadow);
    centered(NameOffset, NameTop, view.rivalName, FontKind::BigBold, DuelText::Rival);
    centered(-NameOffset, PointsTop, ownPoints, FontKind::Normal, DuelText::Hero);
    centered(NameOffset, PointsTop, rivalPoints, FontKind::Normal, DuelText::Rival);
    sprites.SetBlend(BlendMode::Opaque);
}

void DrawTheDuelRequestView(const DuelRequestView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.shown)
        return;
    DrawTheBox(sprites);
    sprites.SetBlend(BlendMode::Additive);
    sprites.SetColor(White);
    Quad(sprites, DuelImageSlot, DuelImageLeft, DuelImageTop, DuelImageSize, DuelImageSize, 1.0f, 1.0f);
    sprites.SetBlend(BlendMode::Opaque);
    Quad(sprites, view.yesHovered ? YesHoverSlot : YesSlot, YesX, ButtonY, ButtonWidth, ButtonHeight, ButtonDu,
         ButtonDv);
    Quad(sprites, view.noHovered ? NoHoverSlot : NoSlot, NoX, ButtonY, ButtonWidth, ButtonHeight, ButtonDu, ButtonDv);
    sprites.SetBlend(BlendMode::Alpha);
    const auto centered =
        [&](std::int32_t x, std::int32_t top, std::string_view utf8, FontKind font, Render::PackedColor color)
    { Ui::ViewText::DrawCentered(text, sprites.Screen(), x, top, utf8, font, Colored(color)); };
    centered(ShadowX, RequestNameTop + 1, view.name, FontKind::BigBold, DuelText::Shadow);
    centered(TextX, RequestNameTop, view.name, FontKind::BigBold, DuelText::RequestName);
    centered(ShadowX, FirstLineTop + 1, view.lines[0], FontKind::Bold, DuelText::Shadow);
    centered(ShadowX, SecondLineTop + 1, view.lines[1], FontKind::Bold, DuelText::Shadow);
    centered(TextX, FirstLineTop, view.lines[0], FontKind::Bold, DuelText::Request);
    centered(TextX, SecondLineTop, view.lines[1], FontKind::Bold, DuelText::Request);
    sprites.SetBlend(BlendMode::Opaque);
}
} // namespace Client::Social
