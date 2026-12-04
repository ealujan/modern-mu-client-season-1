#include "Ui/OldEditInput.h"

#include "Core/Windows1252.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Platform/IClipboard.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldEditWordMovement.h"
#include "Ui/TextField.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Ui
{
std::optional<OldEditKey> EditKeyOf(Input::Key key)
{
    switch (key)
    {
    case Input::Key::Backspace:
        return OldEditKey::Backspace;
    case Input::Key::Delete:
        return OldEditKey::Delete;
    case Input::Key::Left:
        return OldEditKey::Left;
    case Input::Key::Right:
        return OldEditKey::Right;
    case Input::Key::Home:
        return OldEditKey::Home;
    case Input::Key::End:
        return OldEditKey::End;
    case Input::Key::Up:
        return OldEditKey::Up;
    case Input::Key::Down:
        return OldEditKey::Down;
    case Input::Key::PageUp:
        return OldEditKey::PageUp;
    case Input::Key::PageDown:
        return OldEditKey::PageDown;
    case Input::Key::Tab:
        return OldEditKey::Tab;
    case Input::Key::C:
        return OldEditKey::Copy;
    case Input::Key::X:
        return OldEditKey::Cut;
    case Input::Key::V:
        return OldEditKey::Paste;
    case Input::Key::A:
        return OldEditKey::CtrlA;
    default:
        return std::nullopt;
    }
}

bool AnArrowIsDown(const Input::InputState& input)
{
    return input.IsDown(Input::Key::Up) || input.IsDown(Input::Key::Down) || input.IsDown(Input::Key::Left) ||
           input.IsDown(Input::Key::Right);
}

namespace
{
// The keys that restart the caret's blink.
bool RestartsTheBlink(OldEditKey key)
{
    return key != OldEditKey::Delete && key != OldEditKey::Home && key != OldEditKey::End &&
           key != OldEditKey::PageUp && key != OldEditKey::PageDown;
}

void MoveTheCaretByKey(OldEdit& edit, OldEditKey key, bool shift, bool ctrl, const Render::Text::ITextMeasure* measure)
{
    // CL9 milestone 10: the multiline EDIT (the letter body) moves the caret by rows.
    const bool lines = edit.multiline == 1 && measure != nullptr;
    const auto moveInTheLines = [&](EditCaretKey move)
    {
        if (lines)
            MoveTheEditCaret(edit, *measure, move, shift);
        return lines;
    };
    switch (key)
    {
    case OldEditKey::PageUp:
        static_cast<void>(moveInTheLines(EditCaretKey::PageUp));
        break;
    case OldEditKey::PageDown:
        static_cast<void>(moveInTheLines(EditCaretKey::PageDown));
        break;
    case OldEditKey::Left:
        if (ctrl)
            edit.text.SetCursor(OldEditWordMovement::CursorAfterCtrlLeft(edit.text.Value(), edit.text.Cursor()), shift);
        else if (!moveInTheLines(EditCaretKey::Left))
            edit.text.MoveLeft(shift);
        break;
    case OldEditKey::Right:
        if (ctrl)
            edit.text.SetCursor(OldEditWordMovement::CursorAfterCtrlRight(edit.text.Value(), edit.text.Cursor()),
                                shift);
        else if (!moveInTheLines(EditCaretKey::Right))
            edit.text.MoveRight(shift);
        break;
    case OldEditKey::Home:
        // Ctrl+Home and Ctrl+End go to the start and the end of the whole text.
        if (ctrl || !moveInTheLines(EditCaretKey::Home))
            edit.text.MoveHome(shift);
        break;
    case OldEditKey::End:
        if (ctrl || !moveInTheLines(EditCaretKey::End))
            edit.text.MoveEnd(shift);
        break;
    case OldEditKey::Up:
        static_cast<void>(moveInTheLines(EditCaretKey::Up));
        break;
    case OldEditKey::Down:
        static_cast<void>(moveInTheLines(EditCaretKey::Down));
        break;
    default:
        break;
    }
}

void CopyFromTheEdit(OldEdit& edit, OldEditKey key, bool ctrl, Platform::IClipboard* clipboard)
{
    // With ES_PASSWORD the Windows EDIT takes neither WM_COPY nor WM_CUT.
    if (!ctrl || clipboard == nullptr || !edit.text.HasSelection() || edit.text.Masked())
        return;
    if (const std::string copied = Core::DecodeWindows1252(edit.text.Selected());
        clipboard->WriteText(copied) && key == OldEditKey::Cut)
    {
        edit.draws = 0;
        edit.text.Backspace();
    }
}
} // namespace

void ApplyKeyToTheEdit(OldEdit& edit, OldEditKey key, bool shift, bool ctrl, Platform::IClipboard* clipboard,
                       const Render::Text::ITextMeasure* measure, const std::function<void(std::int32_t)>& focusNext)
{
    if (RestartsTheBlink(key))
        edit.draws = 0;
    if (!edit.compositionText.empty())
        return;
    switch (key)
    {
    case OldEditKey::Backspace:
        if (ctrl)
            edit.text.InsertBytes(std::string(1, '\x7f'));
        else
            BackspaceInTheEdit(edit);
        break;
    case OldEditKey::Delete:
        // Ctrl+Delete erases to the end only without a selection; with one, EDIT erases only the selected range.
        if (ctrl && !edit.text.HasSelection())
            edit.text.Select(edit.text.Cursor(), edit.text.Size());
        DeleteInTheEdit(edit);
        break;
    case OldEditKey::PageUp:
    case OldEditKey::PageDown:
    case OldEditKey::Left:
    case OldEditKey::Right:
    case OldEditKey::Home:
    case OldEditKey::End:
    case OldEditKey::Up:
    case OldEditKey::Down:
        MoveTheCaretByKey(edit, key, shift, ctrl, measure);
        break;
    case OldEditKey::Tab:
        if (edit.base.parent != 0 && edit.next != 0 && focusNext)
            focusNext(edit.next);
        break;
    case OldEditKey::Copy:
    case OldEditKey::Cut:
        CopyFromTheEdit(edit, key, ctrl, clipboard);
        break;
    case OldEditKey::Paste:
        if (!ctrl || clipboard == nullptr)
            break;
        if (std::optional<std::string> pasted = clipboard->ReadText(); pasted.has_value())
            PasteInTheEdit(edit, *pasted);
        break;
    case OldEditKey::CtrlA:
        // The XP EDIT's Ctrl+A is a no-op: it neither replaces nor moves an existing selection.
        break;
    }
}

void SetTheEditComposition(OldEdit& edit, std::string_view text, std::int32_t start, std::int32_t length)
{
    edit.compositionText.assign(text);
    edit.compositionStart = text.empty() ? 0 : start;
    edit.compositionLength = text.empty() ? 0 : length;
}
} // namespace Client::Ui
