#include "Core/MixedText.h"

#include "Core/Letters.h"
#include "Core/Windows1252.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace Client::Core
{
std::string ReadMixed(std::string_view text)
{
    std::string utf8;
    utf8.reserve(text.size());
    std::size_t at = 0;
    while (at < text.size())
    {
        const std::size_t end = LetterEnd(text, at);
        const std::string_view letter = text.substr(at, end - at);
        // A byte alone, ASCII too, is its windows-1252 letter.
        if (letter.size() == 1)
        {
            utf8 += DecodeWindows1252(letter);
        }
        else
        {
            utf8 += letter;
        }
        at = end;
    }
    return utf8;
}
} // namespace Client::Core
