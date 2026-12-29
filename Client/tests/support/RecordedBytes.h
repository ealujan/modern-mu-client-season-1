#pragma once

#include "Core/MixedText.h"
#include "Core/Windows1252BestFit.h"

#include <string>
#include <string_view>

namespace Client::Tests
{
// A text of the game's state as the recordings under tests/data have it, the original's windows-1252, whether its
// source is already UTF-8 or not (Core::ReadMixed). Not for a name of an actor, which stays bytes, nor for our own
// error messages, which the recordings have in UTF-8.
[[nodiscard]] inline std::string RecordedBytes(std::string_view state)
{
    // ReadMixed only gives UTF-8, which always has its bytes.
    return Core::EncodeWindows1252Xp(Core::ReadMixed(state)).value_or(std::string());
}
} // namespace Client::Tests
