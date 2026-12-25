#pragma once

#include "GameApi.h"
#include "Ui/CursorView.h"

#include <string_view>

// The cursor's skin document (over the world Task 7).
namespace Client::GameGui
{
// The word a document knows the kind by.
[[nodiscard]] GAME_API std::string_view KindOf(Ui::CursorKind kind);
} // namespace Client::GameGui
