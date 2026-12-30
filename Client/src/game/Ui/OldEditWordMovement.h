#pragma once

#include "GameApi.h"

#include <cstddef>
#include <string_view>

// The word boundaries observed in the XP EDIT (Client/docs/research/11-edit-win32.md, «SetText y atajos»). The cursors
// count the letters of `text`, which is UTF-8.
namespace Client::Ui::OldEditWordMovement
{
[[nodiscard]] GAME_API std::size_t CursorAfterCtrlLeft(std::string_view text, std::size_t cursor);
[[nodiscard]] GAME_API std::size_t CursorAfterCtrlRight(std::string_view text, std::size_t cursor);
} // namespace Client::Ui::OldEditWordMovement
