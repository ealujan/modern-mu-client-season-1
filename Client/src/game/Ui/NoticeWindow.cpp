#include "Ui/NoticeWindow.h"

#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Ui/NoticeDrawing.h"
#include "Ui/WindowZones.h"
#include "Tables/TextTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/GameText.h"
#include "Ui/NewUi.h"
#include "Ui/Notices.h"
#include "Ui/TextField.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Ui
{
namespace
{
// 0x6429b0: the box (message_back, slot 0x727), the OK (message_ok_b_all, 0x724) and the cancel (loding_cancel_b_all,
// 0x725), of three frames, and the code box (delete_secret_number, 0x728); all four uploaded by 0x61ccb0, the whole
// game's load.
constexpr Render::TextureSlot OkSlot = Assets::TextureSlots::OkButton;
constexpr Render::TextureSlot CancelSlot = Assets::TextureSlots::CancelButton;
constexpr int BoxWidth = 352;
constexpr int BoxHeight = 113;
constexpr int ButtonWidth = 54;
constexpr int ButtonHeight = 30;
constexpr int ButtonTop = 72;
// 0x642bf0: the buttons' x for each kind.
constexpr int OkLeft = 149;
constexpr int OkCancelOkLeft = 98;
constexpr int OkCancelCancelLeft = 200;
constexpr int CodeOkLeft = 209;
constexpr int CodeCancelLeft = 264;
// The 171 × 23 code box at (+32, +76), and 0x6436c0's EDIT: ES_PASSWORD, digits only, EM_LIMITTEXT(7).
constexpr int CodeBoxLeft = 32;
constexpr int CodeBoxTop = 76;
constexpr int CodeBoxWidth = 171;
constexpr int CodeBoxHeight = 23;
constexpr std::size_t CodeDigits = 7;
// 0x643100 splits a single text into two rows under 52 bytes (0x632c90).
constexpr std::size_t LineBytes = 52;
constexpr std::size_t MaxLines = 2;

Rect ButtonAt(const Rect& box, int left)
{
    return Rect{.x = box.x + left, .y = box.y + ButtonTop, .width = ButtonWidth, .height = ButtonHeight};
}

// 0x467b10 with [+0x4c] at 1: 0 to 9.
bool IsDigit(char byte)
{
    return byte >= '0' && byte <= '9';
}
} // namespace

NoticeLayout LayoutNotice(Core::PixelSize screen)
{
    const int x = (screen.width - BoxWidth) / 2;
    const int y = (screen.height - BoxHeight) / 2;
    const Rect box{.x = x, .y = y, .width = BoxWidth, .height = BoxHeight};
    return NoticeLayout{.box = box, .ok = ButtonAt(box, OkLeft)};
}

NoticeWindow::NoticeWindow(TextureSizes sizes, const Tables::TextTable* texts)
    : m_sizes(std::move(sizes)), m_texts(texts), m_ok(OkSlot, ButtonWidth, ButtonHeight),
      m_cancel(CancelSlot, ButtonWidth, ButtonHeight), m_code(CodeDigits, true)
{
}

void NoticeWindow::Open(NoticeId notice, std::string_view argument)
{
    m_zones.Opened();
    m_notice = notice;
    m_argument = argument;
    m_ok = Button(OkSlot, ButtonWidth, ButtonHeight);
    m_cancel = Button(CancelSlot, ButtonWidth, ButtonHeight);
    // 0x553570(1) in 0x6436c0: the code empties on opening.
    m_code.Clear();
}

void NoticeWindow::Close()
{
    m_notice.reset();
}

bool NoticeWindow::IsOpen() const
{
    return m_notice.has_value();
}

std::optional<NoticeId> NoticeWindow::Notice() const
{
    return m_notice;
}

Rect NoticeWindow::Bounds(Core::PixelSize screen) const
{
    return Rect{.x = 0, .y = 0, .width = screen.width, .height = screen.height};
}

std::optional<NoticeId> NoticeWindow::Step(const Input::InputState& input, Core::PixelSize screen, NewUiTurn turn)
{
    if (!m_notice)
    {
        return std::nullopt;
    }
    Place(screen);
    const NoticeKind kind = KindOf(*m_notice);
    if (kind == NoticeKind::NoButton)
    {
        return std::nullopt;
    }
    if (kind == NoticeKind::Code)
    {
        for (const char byte : input.Text())
        {
            if (byte == Input::BackspaceChar)
            {
                m_code.Backspace();
            }
            else if (IsDigit(byte))
            {
                m_code.Type(std::string_view(&byte, 1));
            }
        }
    }
    const std::optional<Point> mouse = MouseOfTheTurn(turn, input, screen);
    const bool ok = m_ok.Step(input, mouse, turn.buttonClicked);
    const bool withCancel = kind == NoticeKind::OkCancel || kind == NoticeKind::Code;
    const bool cancel = withCancel && m_cancel.Step(input, mouse, turn.buttonClicked);
    if (!turn.logic)
    {
        return std::nullopt;
    }
    const bool escape = input.TakePress(Input::Key::Escape);
    const bool enter = !ok && input.TakePress(Input::Key::Enter);
    if (!ok && !cancel && (enter || escape))
    {
        if (turn.buttonClicked)
        {
            turn.buttonClicked();
        }
    }
    if (ok || enter || (escape && !withCancel))
    {
        const NoticeId closed = *m_notice;
        Close();
        return closed;
    }
    if (cancel || escape)
    {
        // 0x6436a0: the id at −1 and closes; the code field hides and empties (the original leaves it with the focus:
        // Q-C116, not reproduced).
        Close();
        m_code.Clear();
    }
    return std::nullopt;
}

const NoticeControls& NoticeWindow::Layout() const
{
    return m_layout;
}

std::string_view NoticeWindow::Code() const
{
    return m_code.Value();
}

std::string NoticeWindow::TakeCode()
{
    std::string code(m_code.Value());
    m_code.Clear();
    return code;
}

bool NoticeWindow::WantsTextInput() const
{
    return m_notice && KindOf(*m_notice) == NoticeKind::Code;
}

void NoticeWindow::SetZones(WindowZones zones)
{
    m_zones.Set(std::move(zones));
}

namespace
{
// The rows of the notice's text: one centered, two on the left, or none.
std::vector<std::string> RowsOf(const Tables::TextTable* texts, NoticeId notice, std::string_view argument)
{
    std::vector<std::string> rows;
    const std::optional<NoticeTexts> noticeTexts = TextsOf(notice);
    if (!noticeTexts)
    {
        return rows;
    }
    const std::optional<std::string_view> first = TextAt(texts, noticeTexts->first);
    if (noticeTexts->second)
    {
        const std::optional<std::string_view> second = TextAt(texts, *noticeTexts->second);
        rows.push_back(Core::DecodeWindows1252(first.value_or(std::string_view{})));
        rows.push_back(Core::DecodeWindows1252(second.value_or(std::string_view{})));
    }
    else if (first && !first->empty())
    {
        // Only the 0x5e is a format, with the chosen one's name (sprintf in 0x6431b0).
        const std::string_view name = argument;
        const std::string placed =
            notice == ConfirmDeletionNotice ? PlaceArguments(*first, std::span(&name, 1)) : std::string(*first);
        for (const std::string& line : SplitIntoLines(placed, MaxLines, LineBytes))
        {
            rows.push_back(Core::DecodeWindows1252(line));
        }
    }
    return rows;
}
} // namespace

NoticeView NoticeWindow::View(Core::PixelSize screen)
{
    Place(screen);
    const NoticeLayout layout = LayoutNotice(screen);
    NoticeView view;
    view.left = layout.box.x;
    view.top = layout.box.y;
    view.kind = KindOf(*m_notice);
    view.lines = RowsOf(m_texts, *m_notice, m_argument);
    view.code = m_code.Shown();
    view.ok = m_ok.View();
    view.cancel = m_cancel.View();
    m_zones.Drawn();
    return view;
}

void NoticeWindow::Draw(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, Core::PixelSize screen)
{
    if (!m_notice)
    {
        return;
    }
    DrawNotice(View(screen), sprites, text, m_sizes, screen);
}

NoticeControls NoticeControlsOf(NoticeKind kind, const Rect& box)
{
    NoticeControls controls{.box = box, .ok = std::nullopt, .cancel = std::nullopt, .codeBox = std::nullopt};
    switch (kind)
    {
    case NoticeKind::NoButton:
        break;
    case NoticeKind::Ok:
        controls.ok = ButtonAt(box, OkLeft);
        break;
    case NoticeKind::OkCancel:
        controls.ok = ButtonAt(box, OkCancelOkLeft);
        controls.cancel = ButtonAt(box, OkCancelCancelLeft);
        break;
    case NoticeKind::Code:
        controls.ok = ButtonAt(box, CodeOkLeft);
        controls.cancel = ButtonAt(box, CodeCancelLeft);
        controls.codeBox =
            Rect{.x = box.x + CodeBoxLeft, .y = box.y + CodeBoxTop, .width = CodeBoxWidth, .height = CodeBoxHeight};
        break;
    }
    return controls;
}

void NoticeWindow::Place(Core::PixelSize screen)
{
    const NoticeLayout layout = LayoutNotice(screen);
    const NoticeControls original = NoticeControlsOf(m_notice ? KindOf(*m_notice) : NoticeKind::Ok, layout.box);
    m_layout = NoticeControls{.box = ZoneOr(m_zones, "box", -1, layout.box),
                              .ok = std::nullopt,
                              .cancel = std::nullopt,
                              .codeBox = std::nullopt};
    if (original.ok)
    {
        m_layout.ok = ZoneOr(m_zones, "ok", -1, *original.ok);
        m_ok.SetArea(*m_layout.ok);
    }
    if (original.cancel)
    {
        m_layout.cancel = ZoneOr(m_zones, "cancel", -1, *original.cancel);
        m_cancel.SetArea(*m_layout.cancel);
    }
    if (original.codeBox)
    {
        m_layout.codeBox = ZoneOr(m_zones, "code", -1, *original.codeBox);
    }
}
} // namespace Client::Ui
