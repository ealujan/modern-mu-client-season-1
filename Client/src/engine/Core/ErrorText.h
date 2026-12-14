#pragma once

#include "EngineApi.h"

#include <string>
#include <system_error>

namespace Client::Core
{
// Valid UTF-8 always. error.message() of std::system_category() on Windows is FormatMessageA text in the ANSI page, so
// there the text comes from FormatMessageW; if that has nothing, it is the category name and the number.
[[nodiscard]] ENGINE_API std::string ErrorText(const std::error_code& error);
} // namespace Client::Core
