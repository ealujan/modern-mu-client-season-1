#include "Ui/MenuBar.h"

#include "Core/PixelSize.h"
#include "Ui/MenuBarDrawing.h"
#include "Input/InputState.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Ui/Button.h"
#include "Ui/NewUi.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"
#include "Ui/WindowZones.h"

#include <bit>
#include <cstdint>
#include <optional>
#include <utility>

namespace Client::Ui
{
namespace
{
// 0x641000: the buttons, from server_menu_b_all (slot 0x10) and server_credit_b_all (0x11), and the deco.tga ornament
// (0x12), 189 × 103 with its point at (105, 59).
constexpr Render::TextureSlot MenuSlot = Assets::TextureSlots::LoginMenuButton;
constexpr Render::TextureSlot CreditSlot = Assets::TextureSlots::LoginCreditButton;
constexpr int ButtonWidth = 54;
constexpr int ButtonHeight = 30;
constexpr int OrnamentWidth = 189;
constexpr int OrnamentHeight = 103;
constexpr Point OrnamentPoint{105, 59};

// 0x65f300: x = 30, the width is W − 2 · 30, and the y is −11 minus the height times the float 0xbf71eb85 (0x6baae0),
// slightly smaller than 0.945 in absolute value, minus the bar's height.
constexpr int BarLeft = 30;
constexpr int BarBottomOffset = -11;
constexpr float HeightFactor = -0.945f;
static_assert(std::bit_cast<std::uint32_t>(HeightFactor) == 0xbf71eb85U, "el float de 0x6baae0");

// fild and fmul with the float: the x87 does not round the product to float, and a double holds it exactly (an int
// below 2^29 times the float's 24 bits). _ftol truncates toward 0, like the cast.
int HeightTerm(int height)
{
    return static_cast<int>(static_cast<double>(height) * static_cast<double>(HeightFactor));
}
} // namespace

MenuBarLayout LayoutMenuBar(Core::PixelSize screen)
{
    const int y = BarBottomOffset - HeightTerm(screen.height) - ButtonHeight;
    return LayoutMenuBarAt(BarLeft, y, screen.width - 2 * BarLeft);
}

MenuBarLayout LayoutMenuBarAt(int left, int top, int width)
{
    MenuBarLayout layout;
    layout.bar = Rect{.x = left, .y = top, .width = width, .height = ButtonHeight};
    layout.menu = Rect{.x = left, .y = top, .width = ButtonWidth, .height = ButtonHeight};
    layout.credit = Rect{
        .x = layout.bar.x + layout.bar.width - ButtonWidth, .y = top, .width = ButtonWidth, .height = ButtonHeight};
    layout.ornament = Rect{.x = layout.credit.x - OrnamentPoint.x,
                           .y = layout.credit.y - OrnamentPoint.y,
                           .width = OrnamentWidth,
                           .height = OrnamentHeight};
    return layout;
}

MenuBar::MenuBar(TextureSizes sizes)
    : m_sizes(std::move(sizes)), m_menu(MenuSlot, ButtonWidth, ButtonHeight),
      m_credit(CreditSlot, ButtonWidth, ButtonHeight)
{
}

void MenuBar::Open()
{
    if (m_open)
    {
        return;
    }
    m_open = true;
    m_menu = Button(MenuSlot, ButtonWidth, ButtonHeight);
    m_credit = Button(CreditSlot, ButtonWidth, ButtonHeight);
}

void MenuBar::Close()
{
    m_open = false;
}

bool MenuBar::IsOpen() const
{
    return m_open;
}

void MenuBar::SetZones(WindowZones zones)
{
    m_zones = std::move(zones);
}

Rect MenuBar::Bounds(Core::PixelSize screen) const
{
    return ZoneOr(m_zones, "bar", -1, LayoutMenuBar(screen).bar);
}

std::optional<MenuBarClick> MenuBar::Step(const Input::InputState& input, Core::PixelSize screen, NewUiTurn turn)
{
    if (!m_open)
    {
        return std::nullopt;
    }
    Place(screen);
    const std::optional<Point> mouse = MouseOfTheTurn(turn, input, screen);
    const bool menu = m_menu.Step(input, mouse, turn.buttonClicked);
    const bool credit = m_credit.Step(input, mouse, turn.buttonClicked);
    if (!turn.logic)
    {
        return std::nullopt;
    }
    if (menu)
    {
        return MenuBarClick::Menu;
    }
    if (credit)
    {
        return MenuBarClick::Credit;
    }
    return std::nullopt;
}

MenuBarView MenuBar::View(Core::PixelSize screen) const
{
    const Rect bar = LayoutMenuBar(screen).bar;
    return MenuBarView{
        .left = bar.x, .top = bar.y, .width = bar.width, .menu = m_menu.View(), .credit = m_credit.View()};
}

void MenuBar::Draw(Render::SpriteBatch& sprites, Core::PixelSize screen)
{
    if (!m_open)
    {
        return;
    }
    Place(screen);
    DrawMenuBar(View(screen), sprites, m_sizes);
}

void MenuBar::Place(Core::PixelSize screen)
{
    const MenuBarLayout original = LayoutMenuBar(screen);
    m_layout = MenuBarLayout{.bar = ZoneOr(m_zones, "bar", -1, original.bar),
                             .menu = ZoneOr(m_zones, "menu", -1, original.menu),
                             .credit = ZoneOr(m_zones, "credit", -1, original.credit),
                             .ornament = original.ornament};
    m_menu.SetArea(m_layout.menu);
    m_credit.SetArea(m_layout.credit);
}
} // namespace Client::Ui
