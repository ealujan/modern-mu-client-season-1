#pragma once

#include "EngineApi.h"

#include <cstddef>
#include <string>
#include <string_view>

// The letters of a text that may mix UTF-8 with a single-byte code page: a letter is one well-formed UTF-8 sequence, or
// one byte that belongs to none. In a text of either encoding alone it is that encoding's letter, so what the original
// counts in bytes is counted here in the same letters.
namespace Client::Core
{
// The offset after the letter at `at`, which is before the text's end.
[[nodiscard]] ENGINE_API std::size_t LetterEnd(std::string_view text, std::size_t at);
[[nodiscard]] ENGINE_API std::size_t LettersIn(std::string_view text);
// The whole text if it has no more than `count` letters.
[[nodiscard]] ENGINE_API std::string_view FirstLetters(std::string_view text, std::size_t count);

// strncpy(dest, text, count) over a zeroed buffer: up to the first '\0' and at most `count` letters.
[[nodiscard]] ENGINE_API std::string BoundedCopy(std::string_view text, std::size_t count);
} // namespace Client::Core
