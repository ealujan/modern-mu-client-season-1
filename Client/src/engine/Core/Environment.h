#pragma once

#include "EngineApi.h"

#include <optional>
#include <string>

// The only place in ClientLib, besides the sockets, that branches on the system: std::getenv gives C4996 on MSVC,
// which does not compile with /WX, and on Windows the value comes in UTF-16.
namespace Client::Core
{
// `name` ends in \0 and is UTF-8. The value is UTF-8; nullopt when it is not set or is not valid text. On Windows it
// goes through _wdupenv_s, which returns a heap copy freed here.
[[nodiscard]] ENGINE_API std::optional<std::string> ReadEnvironmentVariable(const char* name);
} // namespace Client::Core
