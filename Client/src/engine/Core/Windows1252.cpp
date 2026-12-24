#include "Core/Windows1252.h"

#include "Core/TextCodec.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::Core
{
namespace
{
constexpr std::array<char32_t, 32> Extension = {
    0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
    0x2039, 0x0152, 0x008d, 0x017d, 0x008f, 0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
    0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178,
};
} // namespace

char32_t Windows1252CodePoint(std::uint8_t byte)
{
    if (byte < 0x80U || byte >= 0xa0U)
    {
        return static_cast<char32_t>(byte);
    }
    return Extension[static_cast<std::size_t>(byte - 0x80U)];
}

std::string DecodeWindows1252(std::string_view bytes)
{
    return Decode(TextEncoding::Windows1252, std::as_bytes(std::span(bytes)));
}
} // namespace Client::Core
