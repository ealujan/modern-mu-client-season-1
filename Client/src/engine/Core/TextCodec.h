#pragma once

#include "Core/Expected.h"
#include "EngineApi.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Core
{
// Text inside the client is UTF-8; these are the code pages of the wire and of the data files.
enum class TextEncoding
{
    Windows1252,
    Windows1250,
    Windows1251,
    Windows1253,
    Windows1254,
    Windows1257,
    Utf8,
};

struct Encoded
{
    std::vector<std::byte> bytes;
    // The '?' written for a letter the page has no byte for.
    std::size_t replaced = 0;
    // The text did not fit in maxBytes; `bytes` stops before the first letter that would not.
    bool cut = false;
};

// ASCII case-insensitive: windows-1252, windows-1250, windows-1251, windows-1253, windows-1254, windows-1257, utf-8.
[[nodiscard]] ENGINE_API std::optional<TextEncoding> TextEncodingNamed(std::string_view name);
[[nodiscard]] ENGINE_API std::string_view NameOf(TextEncoding encoding);

// To UTF-8. A single-byte page never fails; each maximal invalid subpart of utf-8 becomes one U+FFFD.
[[nodiscard]] ENGINE_API std::string Decode(TextEncoding encoding, std::span<const std::byte> bytes);

// Fails only for invalid UTF-8, anywhere in the input, also after the point where the text is cut (so the answer
// does not depend on maxBytes). windows-1252 is the XP profile of ADR 0016.
[[nodiscard]] ENGINE_API Expected<Encoded, std::string> Encode(TextEncoding encoding, std::string_view utf8,
                                                               std::size_t maxBytes);
} // namespace Client::Core
