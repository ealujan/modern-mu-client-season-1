#include "FrontEnd/SelectionBar.h"

#include "Core/PixelSize.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/SpikeSwitch.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace Client::FrontEnd
{
namespace
{
// 0x63e820: the ornament (deco.tga, 0xe) and the buttons of b_create (0xf), server_menu_b_all (0x10),
// b_connect (0x11) and b_delete (0x12), 54 × 30; create, connect and delete with frame 3 as
// disabled.
constexpr Render::TextureSlot DecoSlot = Assets::TextureSlots::SelectionDeco;
constexpr Render::TextureSlot CreateSlot = Assets::TextureSlots::SelectionCreateButton;
constexpr Render::TextureSlot MenuSlot = Assets::TextureSlots::SelectionMenuButton;
constexpr Render::TextureSlot ConnectSlot = Assets::TextureSlots::SelectionConnectButton;
constexpr Render::TextureSlot DeleteSlot = Assets::TextureSlots::SelectionDeleteButton;
constexpr int DisabledFrame = 3;
constexpr int ButtonWidth = 54;
constexpr int ButtonHeight = 30;
constexpr int BarLeft = 22;
constexpr int BarHeight = 54;
constexpr int DecoWidth = 189;
constexpr int DecoHeight = 103;
constexpr int DecoAbove = 46;
constexpr int StripTop = 33;
constexpr int StripHeight = 21;
// The strip of 0x669c70 without a slot and with the alpha of +0x148: 0x8f.
constexpr float StripAlpha = 143.0f / 255.0f;
// Text 1710 of 0x63ec00, at (W − 464, y + 40), with 0xff27d9ff.
constexpr std::size_t RightText = 1710;
constexpr int RightTextFromRight = 464;
constexpr int TextTop = 40;
constexpr Render::Text::TextStyle RightStyle{Render::Text::FontKind::OtherFace12,
                                             Render::Text::TextColors{.text = Render::PackedColor{0xff27d9ff}}};
// 0x63ec45..0x63ecbf: the server notice (+0x511), at (x + 7, y + 40) with the same font, white on 0, before
// 1710. 0x5542f0 does not draw an empty text.
constexpr int NoticeLeft = 7;
constexpr Render::Text::TextStyle NoticeStyle{Render::Text::FontKind::OtherFace12,
                                              Render::Text::TextColors{.text = Render::PackedColor{0xffffffff}}};
// With +0x543, texts 436 and 437 centered at (320, 330) and (320, 348) of 640 × 480
// (0x623690), in black on 0x8000ffff.
constexpr std::size_t BlockedText = 436;
constexpr std::size_t BlockedSiteText = 437;
constexpr int BlockedCenter = 320;
constexpr int BlockedTop = 330;
constexpr int BlockedSiteTop = 348;
constexpr Render::Text::TextStyle BlockedStyle{
    Render::Text::FontKind::OtherFace12,
    Render::Text::TextColors{Render::PackedColor{0xff000000}, Render::PackedColor{0x8000ffff}}};
// The y of 0x65f4b0, with the float 0xbf71eb85 (0x6baae0), like the login bar (MenuBar.cpp).
constexpr float HeightFactor = -0.945f;
static_assert(std::bit_cast<std::uint32_t>(HeightFactor) == 0xbf71eb85U, "el float de 0x6baae0");

Ui::Rect ButtonAt(int x, int y)
{
    return Ui::Rect{.x = x, .y = y, .width = ButtonWidth, .height = ButtonHeight};
}
} // namespace

SelectionBarLayout LayoutSelectionBar(Core::PixelSize screen)
{
    // fild and fmul with the float: the x87 does not round the product, and a double stores it exactly.
    const int y = -static_cast<int>(static_cast<double>(screen.height) * static_cast<double>(HeightFactor)) - BarHeight;
    const int width = screen.width - 2 * BarLeft;
    SelectionBarLayout layout{};
    layout.bar = Ui::Rect{.x = BarLeft, .y = y, .width = width, .height = BarHeight};
    layout.deco = Ui::Rect{.x = screen.width - DecoWidth, .y = y - DecoAbove, .width = DecoWidth, .height = DecoHeight};
    layout.strip = Ui::Rect{.x = BarLeft, .y = y + StripTop, .width = width, .height = StripHeight};
    layout.create = ButtonAt(BarLeft, y);
    layout.menu = ButtonAt(BarLeft + ButtonWidth + 1, y);
    layout.connect = ButtonAt(BarLeft + width - 2 * ButtonWidth - 1, y);
    layout.remove = ButtonAt(BarLeft + width - ButtonWidth, y);
    return layout;
}

SelectionBar::SelectionBar(Ui::TextureSizes sizes, const Tables::TextTable* texts)
    : m_sizes(std::move(sizes)), m_texts(texts),
      m_create(CreateSlot, ButtonWidth, ButtonHeight, std::nullopt, DisabledFrame),
      m_menu(MenuSlot, ButtonWidth, ButtonHeight),
      m_connect(ConnectSlot, ButtonWidth, ButtonHeight, std::nullopt, DisabledFrame),
      m_delete(DeleteSlot, ButtonWidth, ButtonHeight, std::nullopt, DisabledFrame)
{
}

void SelectionBar::SetBlockedAccount(bool blocked)
{
    m_blockedAccount = blocked;
}

void SelectionBar::Enable(bool aFreeSlot, bool aChosenOne)
{
    m_create.SetEnabled(aFreeSlot);
    m_connect.SetEnabled(aChosenOne);
    m_delete.SetEnabled(aChosenOne);
}

void SelectionBar::Open()
{
    m_open = true;
}

void SelectionBar::Close()
{
    m_open = false;
}

bool SelectionBar::IsOpen() const
{
    return m_open;
}

Ui::Rect SelectionBar::Bounds(Core::PixelSize screen) const
{
    return LayoutSelectionBar(screen).bar;
}

std::optional<SelectionBarClick> SelectionBar::Step(const Input::InputState& input, Core::PixelSize screen,
                                                    Ui::NewUiTurn turn)
{
    if (!m_open)
    {
        return std::nullopt;
    }
    Place(screen);
    const std::optional<Ui::Point> mouse = Ui::MouseOfTheTurn(turn, input, screen);
    const bool create = m_create.Step(input, mouse, turn.buttonClicked);
    const bool menu = m_menu.Step(input, mouse, turn.buttonClicked);
    const bool connect = m_connect.Step(input, mouse, turn.buttonClicked);
    const bool remove = m_delete.Step(input, mouse, turn.buttonClicked);
    if (!turn.logic)
    {
        return std::nullopt;
    }
    if (connect)
    {
        return SelectionBarClick::Connect;
    }
    if (menu)
    {
        return SelectionBarClick::Menu;
    }
    if (create)
    {
        return SelectionBarClick::Create;
    }
    if (remove)
    {
        return SelectionBarClick::Delete;
    }
    return std::nullopt;
}

void SelectionBar::Draw(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Core::PixelSize screen,
                        std::string_view serverNotice)
{
    if (!m_open)
    {
        return;
    }
    Place(screen);
    // Spike (claude/spike-rmlui): the RmlUi selection bar and card (selection.rml) draw instead.
    if (Ui::SpikeShows("selection"))
    {
        Ui::SpikeSeenNow().selectionBar = true;
        return;
    }
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(Ui::PixelImage(DecoSlot, m_layout.deco, m_sizes(DecoSlot)));
    sprites.Image(
        Render::UiImage{.slot = std::nullopt,
                        .x = m_layout.strip.x,
                        .y = m_layout.strip.y,
                        .width = m_layout.strip.width,
                        .height = m_layout.strip.height,
                        .color = Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = StripAlpha}});
    // 0x620a00(1) and glColor4f(1, 1, 1, 1): the strip left the texture off and its color (Q-C75).
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    if (!serverNotice.empty())
    {
        text.Draw(Render::Text::DesignX(m_layout.bar.x + NoticeLeft, screen),
                  Render::Text::DesignY(m_layout.bar.y + TextTop, screen), serverNotice, NoticeStyle);
    }
    if (const std::optional<std::string_view> right = Ui::TextAt(m_texts, RightText); right && !right->empty())
    {
        text.Draw(Render::Text::DesignX(screen.width - RightTextFromRight, screen),
                  Render::Text::DesignY(m_layout.bar.y + TextTop, screen), *right, RightStyle);
    }
    if (m_blockedAccount)
    {
        for (const auto& [number, top] :
             {std::pair{BlockedText, BlockedTop}, std::pair{BlockedSiteText, BlockedSiteTop}})
        {
            if (const std::optional<std::string_view> line = Ui::TextAt(m_texts, number); line && !line->empty())
            {
                const Render::Text::TextExtent extent = text.Measure(BlockedStyle.font, *line);
                text.Draw(Render::Text::CenteredAt(BlockedCenter, extent, screen), top, *line, BlockedStyle);
            }
        }
    }
    sprites.Image(m_create.Image(m_sizes));
    sprites.Image(m_menu.Image(m_sizes));
    sprites.Image(m_connect.Image(m_sizes));
    sprites.Image(m_delete.Image(m_sizes));
}

const Ui::Button& SelectionBar::CreateButton() const
{
    return m_create;
}

const Ui::Button& SelectionBar::ConnectButton() const
{
    return m_connect;
}

const Ui::Button& SelectionBar::DeleteButton() const
{
    return m_delete;
}

void SelectionBar::Place(Core::PixelSize screen)
{
    m_layout = LayoutSelectionBar(screen);
    m_create.MoveTo(Ui::Point{m_layout.create.x, m_layout.create.y});
    m_menu.MoveTo(Ui::Point{m_layout.menu.x, m_layout.menu.y});
    m_connect.MoveTo(Ui::Point{m_layout.connect.x, m_layout.connect.y});
    m_delete.MoveTo(Ui::Point{m_layout.remove.x, m_layout.remove.y});
}
} // namespace Client::FrontEnd
