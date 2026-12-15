#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Render/SpriteBatch.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/NewUi.h"
#include "Ui/Notices.h"
#include "Ui/TextField.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The new UI's notice (CL5.5 and CL6.5; 06 § Los avisos and "Los avisos de la selección"): 0x6429b0 and 0x642bf0
// build it, 0x642f00 draws it and 0x642e30 handles it. It darkens the screen with a black base of alpha 0x80 and shows
// its box with the notice's text (Notices.h), split into two rows under 52 bytes (0x643100). The buttons go by its
// kind (KindOf): none, the OK, the OK and the cancel, or those two with the deletion code field, which takes up to 7
// masked digits and empties on opening (0x6436c0). Handled in the step (Q-C81). *Static*.
//
// Not called MessageBox: <windows.h> defines a macro with that name.
namespace Client::Ui
{
struct NoticeLayout
{
    Rect box;
    Rect ok;
};

// 0x6429b0: the 352 × 113 box at ((W − 352) / 2, (H − 113) / 2), and the 54 × 30 OK at (+149, +72), kind 2's.
[[nodiscard]] GAME_API NoticeLayout LayoutNotice(Core::PixelSize screen);

// What the open notice has by its kind (0x642bf0), in pixels: the box, the 54 × 30 OK and cancel, and the 171 × 23
// code box (delete_secret_number, slot 0x728).
struct NoticeControls
{
    Rect box;
    std::optional<Rect> ok;
    std::optional<Rect> cancel;
    std::optional<Rect> codeBox;
};

// The controls `kind` puts in the box `box` (0x642bf0).
[[nodiscard]] GAME_API NoticeControls NoticeControlsOf(NoticeKind kind, const Rect& box);

// What the open notice holds for a frame (front end Task 3).
struct NoticeView
{
    std::int32_t left = 0, top = 0; // LayoutNotice's box
    NoticeKind kind{};
    // None, one row (centered in the box) or two (on the left, one slot each: an empty one leaves its place blank), the
    // 0x5e's name placed.
    std::vector<std::string> lines;
    std::string code; // TextField::Shown: asterisks
    ButtonView ok, cancel;
};

class GAME_API NoticeWindow final : public NewUiWindow
{
public:
    // `texts` may be nullptr (the box without text) and must live as long as the window.
    NoticeWindow(TextureSizes sizes, const Tables::TextTable* texts);

    // 0x65ee60. An open one is replaced. `argument` goes in the "%s" of the 0x5e's text, the only one 0x6431b0 builds
    // with sprintf (the chosen one's name); the others do not use it. The code empties.
    void Open(NoticeId notice, std::string_view argument = {});
    void Close() override;
    [[nodiscard]] bool IsOpen() const override;
    // The whole screen: 0x6429b0 builds it W × H, and its vtable + 8 moves only the box.
    [[nodiscard]] Rect Bounds(Core::PixelSize screen) const override;
    [[nodiscard]] std::optional<NoticeId> Notice() const;

    // 0x642e30 in the step: with OK or Enter (and Esc in kind 2) it closes and returns the notice that closed, for what
    // follows (FollowUpOf); with cancel or Esc in kinds 3 and 4 it closes without returning it; kind 0 does not close.
    // In kind 4, what is typed goes to the code field: digits only. The buttons, Enter and Esc, with the focus.
    std::optional<NoticeId> Step(const Input::InputState& input, Core::PixelSize screen, NewUiTurn turn = {});

    // The open notice's, on the screen of the last step or draw.
    [[nodiscard]] const NoticeControls& Layout() const;

    // Until it is cancelled or another notice opens.
    [[nodiscard]] std::string_view Code() const;
    // The digits, leaving the field empty: 0x643740 copies the EDIT after the OK and empties it.
    [[nodiscard]] std::string TakeCode();

    // With the code field open.
    [[nodiscard]] bool WantsTextInput() const;
    // Where the window's document puts the box, the OK, the cancel and the code field, which the clicks read; the
    // original's boxes where it has none.
    void SetZones(WindowZones zones);
    // 0x642f00's reads and writes, without drawing: it lays the window out for `screen` (Layout() is the last layout,
    // as the draw leaves it) and gives the box, the rows, the code as asterisks and the buttons. The notice is open.
    [[nodiscard]] NoticeView View(Core::PixelSize screen);
    // The fill and NoticeDrawing's draw, until the selection's document draws it (front end Task 6): the base, the box,
    // the OK and the text, with the normal blend (Q-C80).
    void Draw(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Core::PixelSize screen);

private:
    void Place(Core::PixelSize screen);

    TextureSizes m_sizes;
    const Tables::TextTable* m_texts;
    std::optional<NoticeId> m_notice;
    std::string m_argument;
    Button m_ok;
    Button m_cancel;
    TextField m_code;
    NoticeControls m_layout;
    OpenWindowZones m_zones;
};
} // namespace Client::Ui
