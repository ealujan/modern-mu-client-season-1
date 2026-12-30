#include "Ui/TextField.h"

#include "Core/Letters.h"
#include "Core/TextCodec.h"
#include "Core/Utf8.h"
#include "Core/Wipe.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Ui
{
namespace
{
constexpr char32_t FirstPrintable = 0x20;
constexpr char32_t LastPrintable = 0x7e;
constexpr char Star = '*';
constexpr char32_t FirstLatin1Letter = 0xa0;
constexpr char32_t LastLatin1Letter = 0xff;
constexpr std::size_t NoLimit = std::string_view::npos;
// No letter of a single-byte page is longer than this in UTF-8.
constexpr std::size_t LongestLetterOfAPage = 3;

bool IsPrintableAscii(char32_t letter)
{
    return letter >= FirstPrintable && letter <= LastPrintable;
}

// The letters of `utf8` that the field takes; the bytes that are no letter do not enter.
std::string LettersOfTheCharset(std::string_view utf8, bool latin1)
{
    std::string kept;
    for (std::size_t at = 0; at < utf8.size();)
    {
        const std::size_t start = at;
        const std::optional<char32_t> letter = Core::ReadUtf8CodePoint(utf8, at);
        if (!letter)
        {
            ++at;
            continue;
        }
        if (IsPrintableAscii(*letter) || (latin1 && *letter >= FirstLatin1Letter && *letter <= LastLatin1Letter))
            kept += utf8.substr(start, at - start);
    }
    return kept;
}

// `utf8` as `encoding` writes it in at most `maxBytes`, read back: a letter without a byte is already its substitute.
// Nothing if `utf8` is not UTF-8.
std::optional<std::string> AsTheEncodingWritesIt(Core::TextEncoding encoding, std::string_view utf8,
                                                 std::size_t maxBytes = NoLimit)
{
    const auto encoded = Core::Encode(encoding, utf8, maxBytes);
    if (!encoded.HasValue())
        return std::nullopt;
    return Core::Decode(encoding, encoded.Value().bytes);
}

// Gives `take` the bytes of each of letters that `encoding` can write, one at a time: a whole password is never built
// in a block of the heap that is freed without a wipe (ADR 0033).
template <typename Take> void ForTheBytesOfEachLetter(Core::TextEncoding encoding, std::string_view letters, Take take)
{
    for (std::size_t at = 0; at < letters.size();)
    {
        const std::size_t end = Core::LetterEnd(letters, at);
        take(Core::Encode(encoding, letters.substr(at, end - at), NoLimit).Value().bytes);
        at = end;
    }
}

std::size_t SizeIn(Core::TextEncoding encoding, std::string_view letters)
{
    std::size_t size = 0;
    ForTheBytesOfEachLetter(encoding, letters, [&size](const std::vector<std::byte>& bytes) { size += bytes.size(); });
    return size;
}

std::size_t OffsetOf(std::string_view utf8, std::size_t letter)
{
    return Core::FirstLetters(utf8, letter).size();
}
} // namespace

TextField::TextField(std::size_t maxBytes, bool masked, Charset charset)
    : m_maxBytes(maxBytes), m_masked(masked), m_charset(charset)
{
    // A password that grows must not leave a copy behind in the buffer it outgrew: Clear only overwrites the last one.
    if (masked)
        m_value.reserve(maxBytes * LongestLetterOfAPage);
}

void TextField::Type(std::string_view utf8)
{
    if (m_charset == Charset::Windows1252Xp)
    {
        if (const std::optional<std::string> written = AsTheEncodingWritesIt(m_encoding, utf8))
            InsertWhatFits(*written);
        return;
    }
    InsertWhatFits(LettersOfTheCharset(utf8, m_charset == Charset::Latin1));
}

void TextField::InsertWhatFits(std::string_view utf8)
{
    const std::string inserted = AsTheEncodingWritesIt(m_encoding, utf8, RoomInBytes()).value_or(std::string());
    if (inserted.empty())
        return;
    EraseSelection();
    m_value.insert(OffsetOf(m_value, m_cursor), inserted);
    m_cursor += Core::LettersIn(inserted);
    m_anchor = m_cursor;
}

std::size_t TextField::RoomInBytes() const
{
    const std::size_t kept = Size() - SizeIn(m_encoding, Selected());
    return kept < m_maxBytes ? m_maxBytes - kept : 0;
}

void TextField::PasteUTF8(std::string_view utf8)
{
    const std::optional<std::string> written = AsTheEncodingWritesIt(m_encoding, utf8);
    if (!written)
        return;
    EraseSelection();
    constexpr std::string_view Ends("\r\0", 2);
    InsertWhatFits(std::string_view(*written).substr(0, written->find_first_of(Ends)));
}

void TextField::Backspace()
{
    if (HasSelection())
    {
        EraseSelection();
        return;
    }
    if (m_allSelected)
    {
        Clear();
        return;
    }
    if (m_cursor == 0)
        return;
    m_anchor = m_cursor - 1;
    EraseSelection();
}

void TextField::Delete()
{
    if (!HasSelection())
    {
        if (m_cursor >= Letters())
            return;
        m_anchor = m_cursor + 1;
    }
    EraseSelection();
}

void TextField::Clear()
{
    Core::Wipe(m_value);
    m_anchor = 0;
    m_cursor = 0;
    m_firstShown = 0;
    m_allSelected = false;
}

void TextField::SetText(std::string_view utf8)
{
    // Decode leaves no part that is not UTF-8, so there is always something to write.
    const std::string readable = Core::Decode(Core::TextEncoding::Utf8, std::as_bytes(std::span(utf8)));
    m_value = std::string_view(AsTheEncodingWritesIt(m_encoding, readable).value_or(std::string()));
    m_cursor = Letters();
    m_anchor = m_cursor;
    m_firstShown = 0;
    m_allSelected = false;
}

void TextField::SetEncoded(std::string_view bytes)
{
    SetText(Core::Decode(m_encoding, std::as_bytes(std::span(bytes))));
}

void TextField::Insert(std::string_view utf8)
{
    const auto encoded = Core::Encode(m_encoding, utf8, RoomInBytes());
    if (encoded.HasValue() && !encoded.Value().cut)
        InsertWhatFits(utf8);
}

void TextField::SetEncoding(Core::TextEncoding encoding)
{
    m_encoding = encoding;
    m_value = std::string_view(AsTheEncodingWritesIt(encoding, m_value).value_or(std::string()));
    m_anchor = std::min(m_anchor, Letters());
    m_cursor = std::min(m_cursor, Letters());
}

void TextField::SetLimit(std::size_t maxBytes)
{
    m_maxBytes = maxBytes;
}

void TextField::SelectAll()
{
    m_anchor = 0;
    m_cursor = Letters();
    m_allSelected = true;
}

void TextField::Deselect()
{
    MoveEnd();
}

bool TextField::AllSelected() const
{
    return m_allSelected;
}

std::size_t TextField::Cursor() const
{
    return m_cursor;
}

std::size_t TextField::SelectionBegin() const
{
    return std::min(m_anchor, m_cursor);
}

std::size_t TextField::SelectionEnd() const
{
    return std::max(m_anchor, m_cursor);
}

bool TextField::HasSelection() const
{
    return m_anchor != m_cursor;
}

void TextField::SetCursor(std::size_t position, bool extend)
{
    position = std::min(position, Letters());
    if (!extend)
    {
        m_anchor = position;
    }
    else if (!HasSelection())
    {
        m_anchor = m_cursor;
    }
    m_cursor = position;
    m_allSelected = HasSelection() && SelectionBegin() == 0 && SelectionEnd() == Letters();
}

void TextField::Select(std::size_t anchor, std::size_t caret)
{
    m_anchor = std::min(anchor, Letters());
    m_cursor = std::min(caret, Letters());
    m_allSelected = HasSelection() && SelectionBegin() == 0 && SelectionEnd() == Letters();
}

void TextField::MoveLeft(bool extend)
{
    SetCursor(m_cursor == 0 ? 0 : m_cursor - 1, extend);
}

void TextField::MoveRight(bool extend)
{
    SetCursor(m_cursor + 1, extend);
}

void TextField::MoveHome(bool extend)
{
    SetCursor(0, extend);
}

void TextField::MoveEnd(bool extend)
{
    SetCursor(Letters(), extend);
}

std::size_t TextField::FirstShown() const
{
    return std::min(m_firstShown, Letters());
}

void TextField::ShowFrom(std::size_t first)
{
    m_firstShown = std::min(first, Letters());
}

void TextField::EraseSelection()
{
    const std::size_t begin = OffsetOf(m_value, SelectionBegin());
    const std::size_t end = OffsetOf(m_value, SelectionEnd());
    m_value.erase(begin, end - begin);
    m_cursor = SelectionBegin();
    m_anchor = m_cursor;
    m_allSelected = false;
}

std::string_view TextField::Value() const&
{
    return m_value;
}

std::string TextField::Encoded() const
{
    std::string encoded;
    encoded.reserve(Size());
    ForTheBytesOfEachLetter(m_encoding, m_value,
                            [&encoded](const std::vector<std::byte>& bytes)
                            {
                                for (const std::byte value : bytes)
                                    encoded.push_back(std::to_integer<char>(value));
                            });
    return encoded;
}

std::string_view TextField::Selected() const&
{
    return LettersBetween(SelectionBegin(), SelectionEnd());
}

std::string_view TextField::LettersBetween(std::size_t begin, std::size_t end) const&
{
    const std::string_view upToTheEnd = Core::FirstLetters(m_value, end);
    return upToTheEnd.substr(OffsetOf(upToTheEnd, begin));
}

std::string TextField::Shown() const
{
    return m_masked ? std::string(Letters(), Star) : m_value;
}

std::size_t TextField::Size() const
{
    return SizeIn(m_encoding, m_value);
}

std::size_t TextField::Letters() const
{
    return Core::LettersIn(m_value);
}

bool TextField::Masked() const
{
    return m_masked;
}
} // namespace Client::Ui
