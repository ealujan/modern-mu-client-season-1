#pragma once

#include "Core/TextCodec.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
// A text of the game's state as the recordings under tests/data have it: the original's windows-1252. A name of an
// actor stays bytes in the state and is not for this one.
[[nodiscard]] inline std::string RecordedBytes(std::string_view state)
{
    const auto encoded = Core::Encode(Core::TextEncoding::Windows1252, state, state.size());
    if (!encoded.HasValue())
    {
        ADD_FAILURE() << "un texto del estado no es UTF-8: " << testing::PrintToString(std::string(state));
        return {};
    }
    const std::vector<std::byte>& bytes = encoded.Value().bytes;
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// The other way: what a recording, or one of the original's literals, has.
[[nodiscard]] inline std::string OfRecordedBytes(std::string_view bytes)
{
    return Core::Decode(Core::TextEncoding::Windows1252, std::as_bytes(std::span(bytes)));
}
} // namespace Client::Tests
