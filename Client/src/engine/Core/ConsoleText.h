#pragma once

#include "EngineApi.h"

#include <cstdio>
#include <string_view>

namespace Client::Core
{
// Writes exactly `utf8`, no newline added. On Windows a console shows it through WriteConsoleW, so the accents come
// out right whatever the console's code page is; a file, a pipe or text that is not valid UTF-8 gets the bytes as
// they are. It never throws: when memory runs out, the bytes go as they are.
ENGINE_API void WriteText(std::FILE* stream, std::string_view utf8) noexcept;
} // namespace Client::Core
