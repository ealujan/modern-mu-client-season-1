#pragma once

#include <cstdint>

// windows-1252 as Windows XP has it (12-codificacion.md, ADR 0016), which the generated tables of CodePageTables.h do
// not have because of its best fits. Internal to the engine library: Core/TextCodec.h is what reads and writes it.
namespace Client::Core::CodePages
{
[[nodiscard]] char32_t Windows1252CodePoint(std::uint8_t byte);
// A BMP code unit passed to WideCharToMultiByte(CP1252, 0) on Windows XP; the fallback is '?'.
[[nodiscard]] std::uint8_t Windows1252XpByte(char16_t codeUnit);
} // namespace Client::Core::CodePages
