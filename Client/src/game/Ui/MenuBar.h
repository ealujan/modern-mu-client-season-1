#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Input/InputState.h"
#include "Render/SpriteBatch.h"
#include "Ui/Button.h"
#include "Ui/NewUi.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <cstdint>
#include <optional>

// The login's bottom bar (+0xe40; 06 § Las ventanas de la UI nueva): 0x641000 builds it, 0x65f300 and 0x6410c0 place
// it, 0x641440 draws it and 0x6411b0 handles the clicks. A backgroundless W − 60 × 30 window with two 54 × 30 buttons
// of three frames: the menu one on the left and the credits one on the right, inside the deco.tga ornament. 0x4c1860
// opens it with the list and it stays open until the login is left. *Static*.
//
// The clicks show, but the scene does nothing with them yet: in the original the menu one opens the Esc window
// (+0x3d0) and the credits one sends C1 04 F4 06 to the CS and opens the +0x4578 one, both unread (P-C13). Handled in
// the step (Q-C81).
namespace Client::Ui
{
// In pixels, with the y from the top.
struct MenuBarLayout
{
    Rect bar;
    Rect menu;
    Rect credit;
    // Already shifted by its point (105, 59).
    Rect ornament;
};

// 0x65f300: the bar at (30, −11 − (int) (H · −0.945f) − 30), with the product at x87 precision and truncated toward
// 0, and W − 60 wide. 0x6410c0: the menu at its corner, the credits at (x + width − 54, y) and the ornament with its
// point at the credits' corner.
[[nodiscard]] GAME_API MenuBarLayout LayoutMenuBar(Core::PixelSize screen);
// The same from the bar's corner and width, which is all the original's rule decides.
[[nodiscard]] GAME_API MenuBarLayout LayoutMenuBarAt(int left, int top, int width);

// What the bar holds for a frame (front end Task 3): its box and its two buttons. The bar's art is the ornament and
// the two buttons' frames.
struct MenuBarView
{
    std::int32_t left = 0, top = 0, width = 0; // LayoutMenuBar's bar
    ButtonView menu, credit;
};

// +0xea or +0x1ca, 0x6411b0.
enum class MenuBarClick : std::uint8_t
{
    Menu,
    Credit,
};

class GAME_API MenuBar final : public NewUiWindow
{
public:
    explicit MenuBar(TextureSizes sizes);

    // 0x65f690: one already open stays as it was.
    void Open();
    void Close() override;
    [[nodiscard]] bool IsOpen() const override;
    // W − 60 × 30 (LayoutMenuBar's `bar`).
    [[nodiscard]] Rect Bounds(Core::PixelSize screen) const override;

    // 0x63c490 on both buttons and, with the focus, 0x6411b0: the button that got a click, the menu first.
    std::optional<MenuBarClick> Step(const Input::InputState& input, Core::PixelSize screen, NewUiTurn turn = {});
    // Where the window's document puts the bar, the menu button and the credits one, which the clicks and Bounds
    // read; the original's boxes where it has none.
    void SetZones(WindowZones zones);
    // 0x641440's reads, without drawing. The bar is open.
    [[nodiscard]] MenuBarView View(Core::PixelSize screen) const;
    // The fill and LoginDrawing's draw, until the document draws it (front end Task 4): the ornament and then both
    // buttons, without labels, with the normal blend (Q-C80).
    void Draw(Render::SpriteBatch& sprites, Core::PixelSize screen);

private:
    void Place(Core::PixelSize screen);

    TextureSizes m_sizes;
    bool m_open = false;
    Button m_menu;
    Button m_credit;
    MenuBarLayout m_layout;
    WindowZones m_zones;
};
} // namespace Client::Ui
