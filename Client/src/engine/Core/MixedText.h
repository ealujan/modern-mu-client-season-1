#pragma once

#include "EngineApi.h"

#include <string>
#include <string_view>

namespace Client::Core
{
// To UTF-8, from a text whose parts come from sources in UTF-8 and in windows-1252: a well-formed UTF-8 sequence stays
// and any other high byte is its windows-1252 letter. It is for texts that are shown, never for one that is compared or
// sent, and it goes away when every source is UTF-8 (docs/superpowers/plans/2026-12-14-utf8-text-and-i18n.md, C6).
[[nodiscard]] ENGINE_API std::string ReadMixed(std::string_view text);
} // namespace Client::Core
