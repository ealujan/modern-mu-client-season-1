#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/LetterWindowViews.h"
#include "Render/SpriteBatch.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <variant>

// The old windows as plain data (interface step 6, social Task 7): what 0x490390's walk reads of each window and of
// the game at the point where it draws it, with its writes in their order, for a document or the temporary drawing
// (Ui/OldWindowViewDrawing) to show. Texts in UTF-8; a look is a kind.
namespace Client::Ui
{
// 0x492500, the frame's part of every window. The base is as the game placed it.
struct OldFrameView
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    bool shadow = false;    // any flag
    bool border = false;    // +0x4c & BorderFlag (the shadow is 10 shorter with it)
    bool titled = false;    // TitleFlag
    bool resizable = false; // ResizeFlag
    // Not the top one, or the friends window closed: kind "apagada" in a document.
    bool dim = false;
    OldText title; // cut to one row of w - 0x32, by the game; empty without one
    bool minimizeShown = false;
    bool stretchShown = false; // the stretch button is there
    bool stretched = false;    // and the window is stretched (its UVs)
    // "normal", "encima" (the mouse over the three buttons and it is the hot one) or "apretado" (with the click).
    std::string minimizeKind = "normal";
    std::string stretchKind = "normal";
    std::string closeKind = "normal";
};

// 0x4a3a90: the two rows of the text (the second 8 under the height of the first, measured) and the buttons.
struct MessageBoxView
{
    std::array<OldText, 2> lines;
    std::array<OldButtonView, 2> buttons;
    std::int32_t buttonCount = 1;
};

// 0x4a3750: the two buttons and the EDIT.
struct AddFriendBoxView
{
    std::array<OldButtonView, 2> buttons;
    EditFieldView field;
};

// A kind with nothing of its own (0x48fb00, in the frame): only the frame is shown.
struct EmptyContent
{
};

using OldWindowContent = std::variant<EmptyContent, MessageBoxView, AddFriendBoxView, FriendsWindowView, ChatWindowView,
                                      LetterReadView, LetterWriteView, WindowListView>;

struct OldWindowView
{
    OldWindowKind kind = OldWindowKind::Frame;
    OldFrameView frame;
    OldWindowContent content;
};

// The blend the content leaves the batch in, which the frame's title bar and border are drawn in: a button that is
// not disabled goes back to the opaque blend (0x45b2e0), and so does the add-a-friend box's EDIT.
[[nodiscard]] GAME_API Render::BlendMode BlendAfterTheContent(const OldWindowContent& content);
// What a window's document leaves the batch for the next ported piece, as the ported drawing left it: white with a
// texture, and the blend of its end (the opaque one of a window that is not on top, the alpha one of a titled window).
GAME_API void LeaveTheBatchAfterTheWindow(Render::SpriteBatch& sprites, const OldWindowView& view);

// The frame as 0x492500 reads it, and its two writes: what it does before the content (nothing, the DC's normal font
// is the caller's) and after it (the title's measure, the DC's bold font and the title's colors, then the normal one).
[[nodiscard]] GAME_API OldFrameView ShapeOfTheFrame(const OldWindowManager& manager, const OldWindow& window,
                                                    const OldWindowDrawView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FinishTheFrame(OldFrameView& frame, const OldWindow& window,
                                                                        const OldWindowDrawContext& context);

// 0x4a3a90's reads and writes (the buttons placed again after a drag, the text colors, the measure of the first row).
[[nodiscard]] GAME_API MessageBoxView FillTheMessageBox(OldWindowManager& manager, OldWindow& window,
                                                        const OldWindowDrawContext& context,
                                                        const OldWindowDrawView& view);

// 0x468320's reads and writes in their order (ViewOfTheEdit) and, for a multiline field, 0x468970's (FillTheEditBar).
// `focused` is the caller's: whether this EDIT has the Windows focus.
[[nodiscard]] GAME_API EditFieldView FillTheEditField(OldEdit& edit, bool focused, const OldWindowDrawContext& context,
                                                      const OldWindowDrawView& view);

// 0x490390's walk, bottom to top, each window at its turn: its frame's and content's reads and writes (re-placing,
// bars, blinks, EDITs, focus as WithCurrentFocus gives it), then `show` with its view, then its portrait (vtable +
// 0x54, view.portrait). Then manager.drawn = 1.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
WalkTheOldWindows(OldWindowManager& manager, const OldWindowDrawContext& context, const OldWindowDrawView& view,
                  const std::function<void(const OldWindowView&)>& show);
// 0x637680: the window list's frame, filled and shown the same way, even when hidden.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
WalkTheWindowList(OldWindowManager& manager, const OldWindowDrawContext& context, const OldWindowDrawView& view,
                  const std::function<void(const OldWindowView&)>& show);
} // namespace Client::Ui
