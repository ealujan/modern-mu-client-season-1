#pragma once

#include "EngineApi.h"

#include <cstdint>
#include <string_view>

namespace Client::Crt
{
// 0x6a0c01 (atoi) → 0x6a0b76 (the CRT's atol) with the "C" locale: the blanks (the space and 0x09 to 0x0d), a '-' or
// a '+' and the digits, with the count in 32 bits that wraps around silently; with '-', negated. Without setlocale,
// like the sscanf of 0x574c8c.
[[nodiscard]] ENGINE_API std::int32_t Atoi(std::string_view text);
} // namespace Client::Crt
