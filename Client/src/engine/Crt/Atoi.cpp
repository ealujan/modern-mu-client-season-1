#include "Crt/Atoi.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Client::Crt
{
std::int32_t Atoi(std::string_view text)
{
    std::size_t at = 0;
    while (at < text.size() && (text[at] == ' ' || (text[at] >= '\t' && text[at] <= '\r')))
        ++at;
    const char sign = at < text.size() ? text[at] : '\0';
    if (sign == '-' || sign == '+')
        ++at;
    std::uint32_t total = 0;
    constexpr std::uint32_t Ten = 10;
    for (; at < text.size() && text[at] >= '0' && text[at] <= '9'; ++at)
        total = total * Ten + static_cast<std::uint32_t>(text[at] - '0');
    if (sign == '-')
        total = 0u - total;
    return static_cast<std::int32_t>(total);
}
} // namespace Client::Crt
