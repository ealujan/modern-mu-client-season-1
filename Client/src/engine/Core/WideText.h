#pragma once

#ifdef _WIN32
#include "EngineApi.h"

#include <optional>
#include <string>
#include <string_view>

namespace Client::Core
{
// Empty optional on invalid input (a lone surrogate, a malformed UTF-8 sequence), never a replacement character.
[[nodiscard]] ENGINE_API std::optional<std::wstring> Utf16FromUtf8(std::string_view utf8);
[[nodiscard]] ENGINE_API std::optional<std::string> Utf8FromUtf16(std::wstring_view utf16);
} // namespace Client::Core
#endif
