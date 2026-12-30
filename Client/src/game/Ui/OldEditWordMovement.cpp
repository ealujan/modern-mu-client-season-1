#include "Ui/OldEditWordMovement.h"

#include "Core/Letters.h"

#include <cstddef>
#include <string_view>

namespace Client::Ui::OldEditWordMovement
{
namespace
{
bool IsSpaceOrTab(char character)
{
    return character == '\t' || character == ' ';
}

bool IsLeftWordWhitespace(char character)
{
    return IsSpaceOrTab(character) || character == '\n';
}

bool IsRightWordWhitespace(char character)
{
    return IsSpaceOrTab(character) || character == '\r';
}

bool IsWordDelimiter(char character)
{
    return character == '\t' || character == '\r' || character == '\n' || character == ' ';
}

// Both walks are of bytes: what they look for is ASCII, which is never a part of another letter.
std::size_t OffsetAfterCtrlLeft(std::string_view text, std::size_t cursor)
{
    // EDIT tells CR from LF and skips the preceding space before looking for the boundary backward.
    while (cursor > 0 && IsLeftWordWhitespace(text[cursor - 1]))
        --cursor;
    while (cursor > 0)
    {
        --cursor;
        if (text[cursor] == '\r')
            return cursor;
        if (IsLeftWordWhitespace(text[cursor]))
            return cursor + 1;
    }
    return cursor;
}

std::size_t OffsetAfterCtrlRight(std::string_view text, std::size_t cursor)
{
    // The forward walk treats CR/LF differently from the EDIT's backward walk.
    if (cursor < text.size() && text[cursor] == '\n')
        return cursor + 1;
    while (cursor < text.size() && IsRightWordWhitespace(text[cursor]))
        ++cursor;
    while (cursor < text.size() && !IsWordDelimiter(text[cursor]))
        ++cursor;
    if (cursor < text.size() && text[cursor] == '\n')
        return cursor + 1;
    while (cursor < text.size() && IsSpaceOrTab(text[cursor]))
        ++cursor;
    return cursor;
}
} // namespace

std::size_t CursorAfterCtrlLeft(std::string_view text, std::size_t cursor)
{
    const std::size_t offset = Core::FirstLetters(text, cursor).size();
    return Core::LettersIn(text.substr(0, OffsetAfterCtrlLeft(text, offset)));
}

std::size_t CursorAfterCtrlRight(std::string_view text, std::size_t cursor)
{
    const std::size_t offset = Core::FirstLetters(text, cursor).size();
    return Core::LettersIn(text.substr(0, OffsetAfterCtrlRight(text, offset)));
}
} // namespace Client::Ui::OldEditWordMovement
