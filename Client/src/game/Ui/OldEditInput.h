#pragma once

#include "GameApi.h"
#include "Input/Key.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace Client::Input
{
class InputState;
}
namespace Client::Render::Text
{
class ITextMeasure;
}

// The same subclass 0x467b10 and the Western Windows EDIT for the chat, the dialogs, friends and letters.
namespace Client::Platform
{
class IClipboard;
} // namespace Client::Platform
namespace Client::Ui
{
struct OldEdit;

enum class OldEditKey : std::uint8_t
{
    Backspace,
    Delete,
    Left,
    Right,
    Home,
    End,
    Up,
    Down,
    Tab,
    Copy,
    Cut,
    Paste,
    CtrlA,
    PageUp,
    PageDown,
};

// The EDIT's key of an editing key event (Input::TextInputEvent::Kind::Key), or none: Enter and the rest belong to
// whoever owns the EDIT.
[[nodiscard]] GAME_API std::optional<OldEditKey> EditKeyOf(Input::Key key);

// 0x467b35..0x467b67: GetAsyncKeyState of 0x26, 0x28, 0x25 and 0x27 (the high byte at 0x80), which the EDIT subclass
// checks with each message.
[[nodiscard]] GAME_API bool AnArrowIsDown(const Input::InputState& input);

// Tab with a parent can ask for the focus in +0x98; EDITs without a parent forward it to the game from GameChat.
GAME_API void ApplyKeyToTheEdit(OldEdit& edit, OldEditKey key, bool shift, bool ctrl,
                                Platform::IClipboard* clipboard = nullptr,
                                const Render::Text::ITextMeasure* measure = nullptr,
                                const std::function<void(std::int32_t)>& focusNext = {});
GAME_API void SetTheEditComposition(OldEdit& edit, std::string_view text, std::int32_t start, std::int32_t length);
} // namespace Client::Ui
