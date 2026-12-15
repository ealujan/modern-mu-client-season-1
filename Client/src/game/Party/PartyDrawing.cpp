#include "Party/PartyDrawing.h"

#include "Math/X87.h"
#include "Party/PartyView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Core/Windows1252BestFit.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/ViewText.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace Client::Party
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::BlendMode;
using Render::Text::FontKind;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// The party's GL colors, with the PUSHes' bits.
constexpr float Bits(std::uint32_t bits)
{
    return std::bit_cast<float>(bits);
}
constexpr Render::Color LifeBack{Bits(0x3e48c8c9u), Bits(0x3d20a0a1u), 0.0f, 1.0f};
constexpr Render::Color LifeTenth{Bits(0x3f7afafbu), Bits(0x3d20a0a1u), 0.0f, 1.0f};

// 0x5a89b0: the bar over the head, 42 × 5 with its shadow (0, 0, 0, 0.5) one point down and right, the border (0.2, 0,
// 0) added, the 38 × 1 background and the 3 × 2 tenths every 4. The "HP" 6 higher.
constexpr float LifeWidth = 42.0f;
constexpr float LifeHeight = 5.0f;
constexpr float LifeInnerWidth = 38.0f;
constexpr float LifeInnerHeight = 1.0f;
constexpr float TenthWidth = 3.0f;
constexpr float TenthHeight = 2.0f;
constexpr std::int32_t TenthStep = 4;
constexpr std::int32_t LifeTextAbove = 6;
constexpr Render::Color LifeShadow{0.0f, 0.0f, 0.0f, 0.5f};
constexpr Render::Color LifeEdge{0.2f, 0.0f, 0.0f, 1.0f};

// 0x5f130a..0x5f168a: the right-hand list.
constexpr double ListRow = 19.0;
constexpr double ListBackLeft = 3.0;
constexpr float ListBackWidth = 50.0f;
constexpr float ListBackHeight = 19.0f;
constexpr double ListBarLeft = 2.0;
constexpr double ListBarTop = 12.0;
constexpr float ListBarWidth = 43.0f;
constexpr float ListBarHeight = 4.0f;
constexpr double ListTenthTop = 13.0;
constexpr std::int32_t ListNameTop = 2;
constexpr Render::Color ListBackColor{0.1f, 0.1f, 0.1f, 0.7f};
constexpr Render::Color ListHoverColor{0.5f, 0.5f, 0.5f, 0.8f};
constexpr Render::Color ListMissingColor{0.3f, 0.0f, 0.0f, 0.5f};
constexpr Render::Color ListFlaggedColor{0.2f, 1.0f, 0.2f, 0.2f};
// Message_box2 (0xfc) at top and bottom, 54 × 3 from x − 5, and the 1-wide sides at x − 4 and x + 47, from y 5.
constexpr std::uint16_t ListEdgeSlot = 0xfc;
constexpr double ListEdgeLeft = 5.0;
constexpr float ListEdgeTop = 2.0f;
constexpr float ListEdgeWidth = 54.0f;
constexpr float ListEdgeHeight = 3.0f;
constexpr float ListEdgeDu = 0.83203125f;
constexpr float ListEdgeDv = 0.625f;
constexpr double ListLeftSide = 4.0;
constexpr double ListRightSide = 47.0;
constexpr float ListSideTop = 5.0f;
constexpr float ListSideWidth = 1.0f;
constexpr Render::Color ListSideColor{Bits(0x3f38b8b9u), Bits(0x3f179798u), Bits(0x3ec2c2c3u), 0.5f};

// The window's texts' places from the corner.
constexpr std::int32_t TitleLeft = 0x23;
constexpr std::int32_t TitleTop = 0xc;
constexpr std::array<std::int32_t, 7> EmptyLineTops{0x32, 0x41, 0x50, 0x64, 0x73, 0x82, 0x91};
constexpr std::int32_t EmptyLineLeft = 0x14;

// 0x5f0df0..0x5f11ad: each member in the open window, every 0x23.
constexpr std::int32_t MemberStep = 0x23;
constexpr std::int32_t MemberLeft = 0x14;
constexpr std::int32_t MemberNameTop = 0x34;
constexpr std::int32_t MemberMapTop = 0x3c;
constexpr std::int32_t MemberCellLeft = 0x5a;
constexpr std::int32_t MemberBarLeft = 0x13;
constexpr std::int32_t MemberBarTop = 0x45;
constexpr float MemberBarWidth = 92.0f;
constexpr float MemberBarHeight = 5.0f;
constexpr std::int32_t MemberLifeTop = 0x46;
constexpr float MemberLifeHeight = 3.0f;
constexpr std::int32_t MemberNumbersLeft = 0x38;
constexpr std::int32_t MemberNumbersTop = 0x4b;
constexpr Render::Color MemberBarColor{0.2f, 0.0f, 0.0f, 1.0f};
constexpr Render::Color MemberLifeColor{Bits(0x3f61e1e2u), Bits(0x3d70f0f1u), 0.0f, 1.0f};
// The kick button, exit_01.jpg (0x118) or exit_02.jpg (0x119) with the left button down, 24 × 24 at (x + 140, y + 55 +
// 0x23 · slot), with its help 13 higher.
constexpr std::uint16_t KickSlot = 0x118;
constexpr std::uint16_t KickPressedSlot = 0x119;
constexpr double KickDrawnLeft = 140.0;
constexpr double KickDrawnTop = 55.0;
constexpr float KickDrawnSize = 24.0f;
constexpr float KickUv = 0.75f;
constexpr std::int32_t KickHelpAbove = 0xd;

void DrawTheMemberLife(const PartyMember& member, std::int32_t x, std::int32_t top, Render::SpriteBatch& sprites,
                       Render::Frame::ITextDrawer& text)
{
    sprites.SetColor(MemberBarColor);
    sprites.ColorQuad(static_cast<float>(x + MemberBarLeft), static_cast<float>(top + MemberBarTop), MemberBarWidth,
                      MemberBarHeight);
    sprites.SetColor(MemberLifeColor);
    sprites.ColorQuad(static_cast<float>(x + MemberLeft), static_cast<float>(top + MemberLifeTop), member.life,
                      MemberLifeHeight);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
    Ui::ViewText::Draw(text, x + MemberNumbersLeft, top + MemberNumbersTop, member.numbers, FontKind::Normal,
                       PartyText::MemberData);
}

void DrawTheKickButton(const PartyMember& member, std::int32_t row, std::int32_t x, std::int32_t y,
                       Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    const float left = F32(static_cast<double>(x) + KickDrawnLeft);
    const float top = F32(static_cast<double>(row) + static_cast<double>(y) + KickDrawnTop);
    Ui::WindowDrawing::Quad(sprites, KickSlot, left, top, KickDrawnSize, KickDrawnSize, KickUv, KickUv);
    if (member.kickPressed)
        Ui::WindowDrawing::Quad(sprites, KickPressedSlot, left, top, KickDrawnSize, KickDrawnSize, KickUv, KickUv);
    if (member.kickHelp.shown)
        Ui::ViewText::Draw(text, Truncate(static_cast<double>(left)),
                           Truncate(static_cast<double>(top)) - KickHelpAbove, member.kickHelp.text, FontKind::Normal,
                           PartyText::KickHelp);
}

void DrawTheMembers(const PartyView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                    Render::Frame::ITextDrawer& text)
{
    std::int32_t row = 0;
    for (const PartyMember& member : view.members)
    {
        Ui::ViewText::Draw(text, x + MemberLeft, row + y + MemberNameTop, member.name, FontKind::Bold,
                           member.leader ? PartyText::Leader : PartyText::Member);
        Ui::ViewText::Draw(text, x + MemberLeft, row + y + MemberMapTop, member.map, FontKind::Normal,
                           PartyText::MemberData);
        Ui::ViewText::Draw(text, x + MemberCellLeft, row + y + MemberMapTop, member.cell, FontKind::Normal,
                           PartyText::MemberData);
        DrawTheMemberLife(member, x, row + y, sprites, text);
        if (member.kickShown)
            DrawTheKickButton(member, row, x, y, sprites, text);
        row += MemberStep;
    }
}

void DrawTheListRow(const PartyListRow& row, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    const float left = row.left;
    const float top = row.top;
    const float barLeft = F32(static_cast<double>(left) - ListBarLeft);
    const float backLeft = F32(static_cast<double>(left) - ListBackLeft);
    sprites.SetBlend(BlendMode::Alpha);
    if (row.backShown)
    {
        sprites.SetColor(row.hovered ? ListHoverColor : ListBackColor);
        sprites.ColorQuad(backLeft, top, ListBackWidth, ListBackHeight);
    }
    sprites.SetColor(LifeBack);
    sprites.ColorQuad(barLeft, F32(static_cast<double>(top) + ListBarTop), ListBarWidth, ListBarHeight);
    sprites.SetColor(LifeTenth);
    const float tenthTop = F32(static_cast<double>(top) + ListTenthTop);
    for (std::int32_t tenth = 0; tenth < row.tenths; ++tenth)
        sprites.ColorQuad(F32(static_cast<double>(tenth * TenthStep) + static_cast<double>(left)), tenthTop, TenthWidth,
                          TenthHeight);
    if (row.mark == "lejos")
    {
        sprites.SetColor(ListMissingColor);
        sprites.ColorQuad(backLeft, top, ListBackWidth, ListBackHeight);
    }
    else if (row.mark == "marcado")
    {
        sprites.SetColor(ListFlaggedColor);
        sprites.ColorQuad(backLeft, top, ListBackWidth, ListBackHeight);
    }
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Alpha);
    Ui::ViewText::Draw(text, Truncate(static_cast<double>(left)), Truncate(static_cast<double>(top)) + ListNameTop,
                       row.name, FontKind::Normal, PartyText::Closed);
}

void DrawTheBar(const PartyView& view, const PartyLifeBar& bar, Render::SpriteBatch& sprites,
                Render::Frame::ITextDrawer& text)
{
    if (bar.hovered)
        Ui::ViewText::Draw(text, static_cast<std::int32_t>(bar.left),
                           static_cast<std::int32_t>(bar.top) - LifeTextAbove, bar.text, view.lifeFont,
                           view.lifeColors);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(LifeShadow);
    sprites.ColorQuad(bar.left + 1.0f, bar.top + 1.0f, LifeWidth, LifeHeight);
    sprites.SetBlend(BlendMode::Additive);
    sprites.SetColor(LifeEdge);
    sprites.ColorQuad(bar.left, bar.top, LifeWidth, LifeHeight);
    sprites.SetColor(LifeBack);
    sprites.ColorQuad(bar.left + 2.0f, bar.top + 2.0f, LifeInnerWidth, LifeInnerHeight);
    sprites.SetColor(LifeTenth);
    for (std::int32_t tenth = 0; tenth < bar.tenths; ++tenth)
        sprites.ColorQuad(bar.left + static_cast<float>(tenth * TenthStep + 2), bar.top + 2.0f, TenthWidth,
                          TenthHeight);
    sprites.SetBlend(BlendMode::Opaque);
}
} // namespace

void DrawTheOpenParty(const PartyView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                      Render::Frame::ITextDrawer& text)
{
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    sprites.SetBlend(BlendMode::Alpha);
    Ui::ViewText::DrawInTitleBox(text, sprites.Screen(), x + TitleLeft, y + TitleTop, view.title, FontKind::Bold,
                                 PartyText::Title);
    if (view.emptyParty)
    {
        for (std::size_t line = 0; line < EmptyLineTops.size(); ++line)
            Ui::ViewText::Draw(text, x + EmptyLineLeft, y + EmptyLineTops[line], view.emptyLines[line],
                               FontKind::Normal, PartyText::Line);
    }
    DrawTheMembers(view, x, y, sprites, text);
    Ui::WindowDrawing::DrawTheCloseQuad(sprites, x, y);
    if (!view.closeHelp.shown)
        return;
    if (const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(view.closeHelp.text))
        Ui::WindowDrawing::DrawTheCloseHelpBox(sprites, text, x, y, *bytes);
}

void DrawTheClosedParty(const PartyView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.listShown)
        return;
    for (const PartyListRow& row : view.list)
        DrawTheListRow(row, sprites, text);
    const float edgeLeft = F32(static_cast<double>(view.listLeft) - ListEdgeLeft);
    Ui::WindowDrawing::Quad(sprites, ListEdgeSlot, edgeLeft, ListEdgeTop, ListEdgeWidth, ListEdgeHeight, ListEdgeDu,
                            ListEdgeDv);
    Ui::WindowDrawing::Quad(sprites, ListEdgeSlot, edgeLeft, view.listEnd, ListEdgeWidth, ListEdgeHeight, ListEdgeDu,
                            ListEdgeDv);
    sprites.SetColor(ListSideColor);
    sprites.ColorQuad(F32(static_cast<double>(view.listLeft) - ListLeftSide), ListSideTop, ListSideWidth,
                      view.listSides);
    sprites.ColorQuad(F32(static_cast<double>(view.listLeft) + ListRightSide), ListSideTop, ListSideWidth,
                      view.listSides);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
}

void DrawThePartyBars(const PartyView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!view.lifeShown)
        return;
    for (const PartyLifeBar& bar : view.life)
        DrawTheBar(view, bar, sprites, text);
    // 0x5a8c81..0x5a8c95.
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(White);
}
} // namespace Client::Party
