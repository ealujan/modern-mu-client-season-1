#include "Core/Utf8.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace Client::Core
{
namespace
{
// The bytes of an ill-formed sequence that one U+FFFD stands for (Unicode's "maximal subpart", as WHATWG decodes).
std::size_t MaximalSubpartLength(std::string_view text, std::size_t offset)
{
    const auto lead = static_cast<unsigned char>(text[offset]);
    std::size_t needed = 0;
    unsigned char lower = 0x80;
    unsigned char upper = 0xbf;
    if (lead >= 0xc2 && lead <= 0xdf)
    {
        needed = 1;
    }
    else if (lead >= 0xe0 && lead <= 0xef)
    {
        needed = 2;
        lower = lead == 0xe0 ? 0xa0 : 0x80;
        upper = lead == 0xed ? 0x9f : 0xbf;
    }
    else if (lead >= 0xf0 && lead <= 0xf4)
    {
        needed = 3;
        lower = lead == 0xf0 ? 0x90 : 0x80;
        upper = lead == 0xf4 ? 0x8f : 0xbf;
    }

    std::size_t length = 1;
    while (length <= needed && offset + length < text.size())
    {
        const auto next = static_cast<unsigned char>(text[offset + length]);
        if (next < lower || next > upper)
        {
            break;
        }
        lower = 0x80;
        upper = 0xbf;
        ++length;
    }
    return length;
}
} // namespace

std::optional<char32_t> ReadUtf8CodePoint(std::string_view text, std::size_t& offset)
{
    if (offset >= text.size())
    {
        return std::nullopt;
    }

    constexpr unsigned char ContinuationMask = 0xc0;
    constexpr unsigned char ContinuationBits = 0x80;
    const auto first = static_cast<unsigned char>(text[offset]);
    std::size_t length = 1;
    char32_t codePoint = first;
    if (first >= 0xc2 && first <= 0xdf)
    {
        length = 2;
        codePoint = first & 0x1f;
    }
    else if (first >= 0xe0 && first <= 0xef)
    {
        length = 3;
        codePoint = first & 0x0f;
    }
    else if (first >= 0xf0 && first <= 0xf4)
    {
        length = 4;
        codePoint = first & 0x07;
    }
    else if (first >= 0x80)
    {
        return std::nullopt;
    }

    if (text.size() - offset < length)
    {
        return std::nullopt;
    }
    for (std::size_t index = 1; index < length; ++index)
    {
        const auto next = static_cast<unsigned char>(text[offset + index]);
        if ((next & ContinuationMask) != ContinuationBits)
        {
            return std::nullopt;
        }
        codePoint = (codePoint << 6) | (next & 0x3f);
    }
    if ((length == 3 && codePoint < 0x800) || (length == 4 && codePoint < 0x10000) ||
        (codePoint >= 0xd800 && codePoint <= 0xdfff) || codePoint > 0x10ffff)
    {
        return std::nullopt;
    }
    offset += length;
    return codePoint;
}

char32_t NextNonAsciiCodePoint(std::string_view text, std::size_t& offset)
{
    if (const std::optional<char32_t> codePoint = ReadUtf8CodePoint(text, offset); codePoint.has_value())
    {
        return *codePoint;
    }
    offset += MaximalSubpartLength(text, offset);
    return ReplacementCodePoint;
}

std::size_t Utf8OffsetOf(std::string_view text, std::size_t characters)
{
    std::size_t offset = 0;
    for (std::size_t read = 0; read < characters && offset < text.size(); ++read)
    {
        static_cast<void>(NextUtf8CodePoint(text, offset));
    }
    return offset;
}
} // namespace Client::Core
