#include "Core/Letters.h"

#include "Core/CStrings.h"
#include "Core/Utf8.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace Client::Core
{
std::size_t LetterEnd(std::string_view text, std::size_t at)
{
    std::size_t end = at;
    return ReadUtf8CodePoint(text, end).has_value() ? end : at + 1;
}

std::size_t LettersIn(std::string_view text)
{
    std::size_t letters = 0;
    for (std::size_t at = 0; at < text.size(); at = LetterEnd(text, at))
    {
        ++letters;
    }
    return letters;
}

std::string_view FirstLetters(std::string_view text, std::size_t count)
{
    std::size_t end = 0;
    for (std::size_t read = 0; read < count && end < text.size(); ++read)
    {
        end = LetterEnd(text, end);
    }
    return text.substr(0, end);
}

std::string BoundedCopy(std::string_view text, std::size_t count)
{
    return std::string(FirstLetters(UpToNul(text), count));
}
} // namespace Client::Core
