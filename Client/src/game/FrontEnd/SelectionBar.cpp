#include "FrontEnd/SelectionBar.h"

#include "Assets/TextureSlots.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Ui/WindowZones.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Render/TextureSlot.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/Widget.h"
#include "FrontEnd/SelectionViews.h"

#include <bit>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <cstddef>

namespace Client::FrontEnd
{
namespace
{
// create, connect and delete with frame 3 as disabled.
// 0x63e820: the buttons of b_create (0xf), server_menu_b_all (0x10), b_connect (0x11) and b_delete (0x12), 54 × 30.
constexpr Render::TextureSlot SelectionCreateSlot = Assets::TextureSlots::SelectionCreateButton;
constexpr Render::TextureSlot SelectionMenuSlot = Assets::TextureSlots::SelectionMenuButton;
constexpr Render::TextureSlot SelectionConnectSlot = Assets::TextureSlots::SelectionConnectButton;
constexpr Render::TextureSlot SelectionDeleteSlot = Assets::TextureSlots::SelectionDeleteButton;
// Text 1710 of 0x63ec00, and with +0x543 texts 436 and 437.
constexpr std::size_t SelectionRightText = 1710;
constexpr std::size_t SelectionBlockedText = 436;
constexpr std::size_t SelectionBlockedSiteText = 437;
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
    return LayoutSelectionBarAt(BarLeft, y, width);
}

SelectionBarLayout LayoutSelectionBarAt(int left, int top, int width)
{
    SelectionBarLayout layout{};
    layout.bar = Ui::Rect{.x = left, .y = top, .width = width, .height = BarHeight};
    // The ornament hangs from the bar's right edge, which is the screen's width less the 22 of its left.
    layout.deco = Ui::Rect{
        .x = left + width + BarLeft - DecoWidth, .y = top - DecoAbove, .width = DecoWidth, .height = DecoHeight};
    layout.strip = Ui::Rect{.x = left, .y = top + StripTop, .width = width, .height = StripHeight};
    layout.create = ButtonAt(left, top);
    layout.menu = ButtonAt(left + ButtonWidth + 1, top);
    layout.connect = ButtonAt(left + width - 2 * ButtonWidth - 1, top);
    layout.remove = ButtonAt(left + width - ButtonWidth, top);
    return layout;
}

SelectionBar::SelectionBar(Ui::TextureSizes sizes, const Tables::TextTable* texts)
    : m_sizes(std::move(sizes)), m_texts(texts),
      m_create(SelectionCreateSlot, ButtonWidth, ButtonHeight, std::nullopt, DisabledFrame),
      m_menu(SelectionMenuSlot, ButtonWidth, ButtonHeight),
      m_connect(SelectionConnectSlot, ButtonWidth, ButtonHeight, std::nullopt, DisabledFrame),
      m_delete(SelectionDeleteSlot, ButtonWidth, ButtonHeight, std::nullopt, DisabledFrame)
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
    m_zones.Opened();
}

void SelectionBar::Close()
{
    m_open = false;
}

bool SelectionBar::IsOpen() const
{
    return m_open;
}

void SelectionBar::SetZones(Ui::WindowZones zones)
{
    m_zones.Set(std::move(zones));
}

Ui::Rect SelectionBar::Bounds(Core::PixelSize screen) const
{
    return Ui::ZoneOr(m_zones, "bar", -1, LayoutSelectionBar(screen).bar);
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

SelectionBarView SelectionBar::View(std::string_view serverNotice, Core::PixelSize screen) const
{
    const Ui::Rect bar = LayoutSelectionBar(screen).bar;
    SelectionBarView view;
    view.left = bar.x;
    view.top = bar.y;
    view.width = bar.width;
    view.create = m_create.View();
    view.menu = m_menu.View();
    view.connect = m_connect.View();
    view.remove = m_delete.View();
    view.serverNotice = Core::DecodeWindows1252(serverNotice);
    view.rightText = Core::DecodeWindows1252(Ui::TextAt(m_texts, SelectionRightText).value_or(std::string_view{}));
    view.blocked = m_blockedAccount;
    if (m_blockedAccount)
    {
        view.blockedLines[0] =
            Core::DecodeWindows1252(Ui::TextAt(m_texts, SelectionBlockedText).value_or(std::string_view{}));
        view.blockedLines[1] =
            Core::DecodeWindows1252(Ui::TextAt(m_texts, SelectionBlockedSiteText).value_or(std::string_view{}));
    }
    m_zones.Drawn();
    return view;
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
    const SelectionBarLayout original = LayoutSelectionBar(screen);
    SelectionBarLayout layout = original;
    layout.create = Ui::ZoneOr(m_zones, "create", -1, original.create);
    layout.menu = Ui::ZoneOr(m_zones, "menu", -1, original.menu);
    layout.connect = Ui::ZoneOr(m_zones, "connect", -1, original.connect);
    layout.remove = Ui::ZoneOr(m_zones, "delete", -1, original.remove);
    m_create.SetArea(layout.create);
    m_menu.SetArea(layout.menu);
    m_connect.SetArea(layout.connect);
    m_delete.SetArea(layout.remove);
}
} // namespace Client::FrontEnd
