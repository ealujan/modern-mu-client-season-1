#include "Ui/OldWindowViews.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/ChatLog.h"
#include "Ui/ChatLogWindow.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/KitColors.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/LetterWindowsDraw.h"
#include "Ui/OldControlViews.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/FriendWindowsDraw.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindows.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace Client::Ui
{
namespace
{
// 0x492500: the title at (x + 9, y + 8), cut to one row of w - 0x32. The colors (0x6c8e5c): the top window's and,
// for the rest, the sum at 0x492838 (0xff9b918d + 0xffc8dce6).
constexpr std::int32_t TitleTextX = 9;
constexpr std::int32_t TitleTextY = 8;
constexpr int TitleWrapCut = 0x32;
constexpr Render::PackedColor TitleColor = Ui::KitColors::Pearl;
constexpr Render::PackedColor DimTitleColor{0xff646e73u};
// 0x492460: the three buttons' rectangle, 0x26 x 9 from x + w - 0x26.
constexpr std::int32_t TitleButtonsWidth = 0x26;
constexpr std::int32_t TitleButtonsHeight = 9;
// 0x4a3a90: the box's text, in white, at (5, 8) of the inner area (which starts at (x + 5, y + 0x15)); the second row 8
// below the first's height (0x6b86c4).
constexpr Render::PackedColor BoxTextColor = Ui::KitColors::White;
constexpr std::int32_t BoxTextX = 5;
constexpr std::int32_t BoxTextY = 8;
constexpr double BoxLineGap = 8.0;
constexpr std::int32_t ClientLeft = 5;
constexpr std::int32_t ClientTop = 0x15;
constexpr std::int32_t TopLeftRect = 1;

// 0x492460(button): the kind of a bar button: the mouse's (the click's) if it is +0xa0's and the mouse is over the
// three; otherwise the idle one.
std::string TitleButtonKind(const OldWindow& window, std::int32_t button, const OldWindowDrawView& view)
{
    const OldWindowBase& base = window.base;
    if (window.frame.hotButton == button &&
        Ui::MouseInRect(view.mouseX, view.mouseY, base.x - TitleButtonsWidth + base.width, base.y + TitleTextY,
                        TitleButtonsWidth, TitleButtonsHeight, TopLeftRect))
        return view.leftClick ? "apretado" : "encima";
    return "normal";
}

// What 0x5542f0 returns on the x87 after drawing `text`: its height in 640 x 480, half if it starts with '\n'.
double HeightOf(const OldWindowDrawContext& context, std::string_view text)
{
    if (text.empty())
        return 0.0;
    const double height = static_cast<double>(context.text.Measure(context.dcFont, text).height) /
                          OldDraw::RatioY(context.sprites.Screen());
    return text.front() == '\n' ? height / 2.0 : height;
}

// A kind's content: its reads and writes (vtable + 0x50), into its view.
template <typename View, typename Filled> Core::Expected<OldWindowContent, std::string> ContentOf(Filled&& filled)
{
    if (!filled.HasValue())
        return Core::Unexpected(std::move(filled).Error());
    return OldWindowContent{std::in_place_type<View>, std::move(filled).Value()};
}

Core::Expected<OldWindowContent, std::string> FillTheContent(OldWindowManager& manager, OldWindow& window,
                                                             const OldWindowDrawContext& context,
                                                             const OldWindowDrawView& view)
{
    switch (window.kind)
    {
    case OldWindowKind::MessageBox:
        return OldWindowContent{std::in_place_type<MessageBoxView>, FillTheMessageBox(manager, window, context, view)};
    case OldWindowKind::AddFriendBox:
        return ContentOf<AddFriendBoxView>(FillTheAddFriendBox(manager, window, context, view));
    case OldWindowKind::FriendsWindow:
        return ContentOf<FriendsWindowView>(FillTheFriendsWindow(manager, window, context, view));
    case OldWindowKind::ChatWindow:
        return ContentOf<ChatWindowView>(FillTheChatWindow(manager, window, context, view));
    case OldWindowKind::LetterReadWindow:
        return ContentOf<LetterReadView>(FillTheReadWindow(manager, window, context, view));
    case OldWindowKind::LetterWriteWindow:
        return ContentOf<LetterWriteView>(FillTheWriteWindow(manager, window, context, view));
    case OldWindowKind::WindowList:
        return ContentOf<WindowListView>(FillTheWindowList(manager, window, context, view));
    case OldWindowKind::Frame:
    case OldWindowKind::FriendTab:
    case OldWindowKind::WindowsTab:
    case OldWindowKind::LettersTab:
        break;
    }
    return OldWindowContent{std::in_place_type<EmptyContent>};
}

// A window's turn: its frame's reads, its content's reads and writes, its frame's writes and `show`, then its portrait
// (vtable + 0x54: 0x48f900, nothing, in all, except a letter's, 0x49a1d0 and 0x498800).
Core::Expected<void, std::string> WalkOne(OldWindowManager& manager, OldWindow& window,
                                          const OldWindowDrawContext& context, const OldWindowDrawView& view,
                                          const std::function<void(const OldWindowView&)>& show)
{
    OldFrameView frame = ShapeOfTheFrame(manager, window, view);
    context.dcFont = Render::Text::FontKind::Normal;
    OldWindowView shown{.kind = window.kind, .frame = {}, .content = EmptyContent{}};
    auto content = FillTheContent(manager, window, context, view);
    if (!content.HasValue())
        return Core::Unexpected(std::move(content).Error());
    shown.content = std::move(content).Value();
    if (auto finished = FinishTheFrame(frame, window, context); !finished.HasValue())
        return finished;
    shown.frame = std::move(frame);
    show(shown);
    return Ui::DrawTheLetterPortrait(window, view);
}
} // namespace

Render::BlendMode BlendAfterTheContent(const OldWindowContent& content)
{
    if (const auto* box = std::get_if<MessageBoxView>(&content))
    {
        const OldButtonView& last = box->buttons[static_cast<std::size_t>(box->buttonCount - 1)];
        return last.kind == "deshabilitado" ? Render::BlendMode::Alpha : Render::BlendMode::Opaque;
    }
    // The chat ends with its buttons and the opaque blend, as the add-a-friend box and the window list do.
    if (std::holds_alternative<AddFriendBoxView>(content) || std::holds_alternative<WindowListView>(content) ||
        std::holds_alternative<ChatWindowView>(content) || std::holds_alternative<LetterReadView>(content))
        return Render::BlendMode::Opaque;
    // The letter being written ends with its buttons: the opaque blend, unless the last one is disabled.
    if (const auto* write = std::get_if<LetterWriteView>(&content))
        return !write->buttons.empty() && write->buttons.back().kind == "deshabilitado" ? Render::BlendMode::Alpha
                                                                                        : Render::BlendMode::Opaque;
    return Render::BlendMode::Alpha;
}

void LeaveTheBatchAfterTheWindow(Render::SpriteBatch& sprites, const OldWindowView& view)
{
    OldDraw::WhiteWithTexture(sprites);
    if (view.frame.dim)
        sprites.SetBlend(Render::BlendMode::Opaque);
    else if (view.frame.titled)
        // The title's line is an untextured rectangle in the alpha blend, which the buttons and the grip do not change.
        sprites.SetBlendWithoutAlphaTest();
    else
        sprites.SetBlend(BlendAfterTheContent(view.content) == Render::BlendMode::Alpha ? Render::BlendMode::Alpha
                                                                                        : Render::BlendMode::Opaque);
}

OldFrameView ShapeOfTheFrame(const OldWindowManager& manager, const OldWindow& window, const OldWindowDrawView& view)
{
    const OldWindowBase& base = window.base;
    OldFrameView frame;
    frame.left = base.x;
    frame.top = base.y;
    frame.width = base.width;
    frame.height = base.height;
    frame.shadow = base.flags != 0;
    frame.border = (base.flags & BorderFlag) != 0;
    frame.titled = (base.flags & TitleFlag) != 0;
    frame.resizable = (base.flags & ResizeFlag) != 0;
    // 0x49258d..0x4925dd: the one at the end of the list with the friends window open is drawn as it is; the rest, in
    // gray.
    frame.dim = LastOldWindow(manager) != base.id || !view.friendsOpen;
    frame.minimizeShown = (base.flags & MinimizeFlag) != 0;
    frame.stretchShown = (base.flags & StretchFlag) != 0;
    frame.stretched = window.frame.stretched != 0;
    frame.minimizeKind = TitleButtonKind(window, 1, view);
    frame.stretchKind = TitleButtonKind(window, 2, view);
    frame.closeKind = TitleButtonKind(window, 3, view);
    return frame;
}

Core::Expected<void, std::string> FinishTheFrame(OldFrameView& frame, const OldWindow& window,
                                                 const OldWindowDrawContext& context)
{
    if (!frame.titled)
        return {};
    context.dcFont = Render::Text::FontKind::Bold;
    context.textColors = Render::Text::TextColors{.text = frame.dim ? DimTitleColor : TitleColor};
    // 0x459c70(title, row, w - 0x32, 1, 0x100, 0, 0), with the DC's font.
    auto wrapped = Ui::WrapByWidth(window.frame.title.value_or(std::string()), context.text, context.dcFont,
                                   context.sprites.Screen(), window.base.width - TitleWrapCut, 1, 0);
    if (!wrapped.HasValue())
        return Core::Unexpected(std::move(wrapped).Error());
    const std::string title = wrapped.Value().lines.empty() ? std::string() : wrapped.Value().lines[0];
    frame.title = OldText{.text = Core::DecodeWindows1252(title),
                          .left = window.base.x + TitleTextX,
                          .top = window.base.y + TitleTextY,
                          .font = context.dcFont,
                          .colors = context.textColors};
    context.dcFont = Render::Text::FontKind::Normal;
    return {};
}

MessageBoxView FillTheMessageBox(OldWindowManager& manager, OldWindow& window, const OldWindowDrawContext& context,
                                 const OldWindowDrawView& view)
{
    if (window.base.state == DraggedWindow || window.base.state == ResizedWindow)
        SettleTheButtons(manager, window);
    context.textColors = Render::Text::TextColors{.text = BoxTextColor};
    const OldWindowBase& base = window.base;
    MessageBoxView box;
    const std::int32_t x = base.x + BoxTextX + ClientLeft;
    const std::string& first = window.box.lines[0];
    box.lines[0] = OldText{.text = Core::DecodeWindows1252(first),
                           .left = x,
                           .top = base.y + BoxTextY + ClientTop,
                           .font = context.dcFont,
                           .colors = context.textColors};
    const std::string& second = window.box.lines[1];
    if (!second.empty())
    {
        const double height = HeightOf(context, first);
        box.lines[1] = OldText{.text = Core::DecodeWindows1252(second),
                               .left = x,
                               .top = base.y + OldDraw::Truncate(height + BoxLineGap) + ClientTop,
                               .font = context.dcFont,
                               .colors = context.textColors};
    }
    box.buttonCount = window.box.oneButton == 0 ? 2 : 1;
    for (std::int32_t at = 0; at < box.buttonCount; ++at)
    {
        const OldButton& button = window.box.buttons[static_cast<std::size_t>(at)];
        box.buttons[static_cast<std::size_t>(at)] = ViewOfTheButton(button, context, view);
        if (button.label)
            context.textColors = Render::Text::TextColors{.text = Ui::KitColors::Pearl};
    }
    return box;
}

EditFieldView FillTheEditField(OldEdit& edit, bool focused, const OldWindowDrawContext& context,
                               const OldWindowDrawView& view)
{
    EditFieldView field;
    field.field = &edit;
    // IsWindowVisible: vtable + 4 (0x468260) hides it with state 3.
    if (edit.base.state == HiddenWindow)
        return field;
    field.shown = true;
    field.focused = focused;
    // The writes (+0x80, the caret's height, the rows and the first column in view) are the view's.
    field.edit = ViewOfTheEdit(edit, focused, context);
    // 0x46894e: with +0xc4 at 1, the bar (0x468970).
    if (edit.multiline == 1)
        field.bar = FillTheEditBar(edit, static_cast<std::int32_t>(EditLines(edit, context.text).size()), view);
    return field;
}

Core::Expected<void, std::string> WalkTheOldWindows(OldWindowManager& manager, const OldWindowDrawContext& context,
                                                    const OldWindowDrawView& view,
                                                    const std::function<void(const OldWindowView&)>& show)
{
    for (const std::int32_t id : manager.order)
    {
        OldWindow* window = FindTheOldWindow(manager, id);
        if (window == nullptr || window->base.state == HiddenWindow || window->base.state == MinimizedWindow)
            continue;
        if (auto drawn = WalkOne(manager, *window, context, OldDraw::WithCurrentFocus(manager, view), show);
            !drawn.HasValue())
            return drawn;
    }
    manager.drawn = 1;
    return {};
}

Core::Expected<void, std::string> WalkTheWindowList(OldWindowManager& manager, const OldWindowDrawContext& context,
                                                    const OldWindowDrawView& view,
                                                    const std::function<void(const OldWindowView&)>& show)
{
    return WalkOne(manager, manager.windowList, context, view, show);
}
} // namespace Client::Ui
