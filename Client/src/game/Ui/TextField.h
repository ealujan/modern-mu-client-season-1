#pragma once

#include "Core/TextCodec.h"
#include "GameApi.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// A UI text field (CL5.5). It holds UTF-8, and only the letters that its encoding (the server's) can write: what is
// typed becomes at once what the server will get. The limit counts the server's bytes, like the original's
// EM_LIMITTEXT; the positions (the caret, the selection, the first in view) count letters. The table is in
// test_text_field.cpp.
//
// No operator<<: its contents are never printed, not even to the log. The tests' PrintTo
// (tests/support/UiPrinters.h) writes the length.
namespace Client::Ui
{
class GAME_API TextField
{
public:
    // What may be typed: printable ASCII; that and Latin-1's U+00A0 to U+00FF; or every letter, as the field's encoding
    // writes it (with windows-1252, Windows XP's profile: best fit, and '?' for a letter without a byte).
    enum class Charset : std::uint8_t
    {
        Ascii,
        Latin1,
        Windows1252Xp,
    };

    TextField(std::size_t maxBytes, bool masked, Charset charset = Charset::Ascii);

    // Adds text until the field is full. In Windows1252Xp it rejects the whole sequence if it is not valid UTF-8; the
    // first letter that goes in replaces the selection.
    void Type(std::string_view utf8);
    // The text up to a CR or NUL, until the field is full. A valid text with nothing before them also replaces the
    // selection.
    void PasteUTF8(std::string_view utf8);
    // The selection, or the letter before the cursor.
    void Backspace();
    // Like Backspace, but the letter after the cursor.
    void Delete();
    // Empties it, overwriting the bytes it held.
    void Clear();
    // WM_SETTEXT (the EDITs' vtable + 0x4c, 0x467ee0): sets the text without the EM_LIMITTEXT cap, which only stops
    // what is typed, nor what may be typed. Leaves the cursor at the end, nothing selected and the view from the first
    // letter.
    void SetText(std::string_view utf8);
    // SetText with the server's bytes: a name, a letter's subject or the chat's buffers.
    void SetEncoded(std::string_view bytes);
    // The text, control letters included, at the cursor or in place of the selection, only if it all fits: Enter's
    // "\r\n" in the multi-line EDIT (Ui/OldEditLines.h).
    void Insert(std::string_view utf8);
    // The server's encoding, windows-1252 until this says another. What the field holds stays, as the new one writes
    // it.
    void SetEncoding(Core::TextEncoding encoding);
    // EM_LIMITTEXT (0x467f30, the EDITs' vtable + 0x3c): the cap on what is typed. What it already has stays.
    void SetLimit(std::size_t maxBytes);
    // EM_SETSEL(0, −1): all selected. EM_SETSEL(−2, −1) and EM_SETSEL(10000, −1): the cursor at the end, nothing
    // selected.
    void SelectAll();
    void Deselect();
    [[nodiscard]] bool AllSelected() const;
    [[nodiscard]] std::size_t Cursor() const;
    [[nodiscard]] std::size_t SelectionBegin() const;
    [[nodiscard]] std::size_t SelectionEnd() const;
    [[nodiscard]] bool HasSelection() const;
    void SetCursor(std::size_t position, bool extend = false);
    void Select(std::size_t anchor, std::size_t caret);
    void MoveLeft(bool extend = false);
    void MoveRight(bool extend = false);
    void MoveHome(bool extend = false);
    void MoveEnd(bool extend = false);
    // ES_AUTOHSCROLL: the first letter in view of the one-line EDIT (Ui::FollowTheCaretAcross); Clear and SetText take
    // it back to 0.
    [[nodiscard]] std::size_t FirstShown() const;
    void ShowFrom(std::size_t first);

    // UTF-8. Valid until the next change.
    [[nodiscard]] std::string_view Value() const&;
    // Does not compile on a temporary field: the view would dangle.
    std::string_view Value() const&& = delete;
    // The bytes that the server gets, which its rules check.
    [[nodiscard]] std::string Encoded() const;
    // Valid until the next change.
    [[nodiscard]] std::string_view Selected() const&;
    std::string_view Selected() const&& = delete;
    // Those from `begin` up to `end`, which stop at the last one. Valid until the next change.
    [[nodiscard]] std::string_view LettersBetween(std::size_t begin, std::size_t end) const&;
    std::string_view LettersBetween(std::size_t begin, std::size_t end) const&& = delete;
    // What is drawn: its contents, or an asterisk per letter for the password.
    [[nodiscard]] std::string Shown() const;
    // The bytes of Encoded().
    [[nodiscard]] std::size_t Size() const;
    [[nodiscard]] std::size_t Letters() const;
    [[nodiscard]] bool Masked() const;

private:
    void EraseSelection();
    // The letters of `utf8`, which the encoding can write, until the field is full.
    void InsertWhatFits(std::string_view utf8);
    // The room left for what replaces the selection.
    [[nodiscard]] std::size_t RoomInBytes() const;

    std::size_t m_maxBytes;
    bool m_masked;
    Charset m_charset;
    Core::TextEncoding m_encoding = Core::TextEncoding::Windows1252;
    std::string m_value;
    std::size_t m_anchor = 0;
    std::size_t m_cursor = 0;
    std::size_t m_firstShown = 0;
    bool m_allSelected = false;
};
} // namespace Client::Ui
