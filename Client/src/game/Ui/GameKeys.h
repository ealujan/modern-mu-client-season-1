#pragma once

#include "GameApi.h"
#include "Input/Key.h"

#include <cstdint>
#include <functional>

namespace Client::Input
{
class InputState;
} // namespace Client::Input

namespace Client::Ui
{
struct GameUiState;

// A MuRet key and its Windows virtual key, the one the original passes to GetAsyncKeyState and that indexes the
// latches at 0x77f36d4.
struct GameKey
{
    Input::Key key;
    std::uint8_t virtualKey;
};

inline constexpr GameKey TabKey{Input::Key::Tab, 0x09};
inline constexpr GameKey EscapeKey{Input::Key::Escape, 0x1b};
inline constexpr GameKey PageUpKey{Input::Key::PageUp, 0x21};
inline constexpr GameKey PageDownKey{Input::Key::PageDown, 0x22};
inline constexpr GameKey UpKey{Input::Key::Up, 0x26};
inline constexpr GameKey DownKey{Input::Key::Down, 0x28};
inline constexpr GameKey SpaceKey{Input::Key::Space, 0x20};
inline constexpr GameKey F1Key{Input::Key::F1, 0x70};
inline constexpr GameKey F2Key{Input::Key::F2, 0x71};
inline constexpr GameKey F3Key{Input::Key::F3, 0x72};
inline constexpr GameKey F4Key{Input::Key::F4, 0x73};
inline constexpr GameKey F5Key{Input::Key::F5, 0x74};
inline constexpr GameKey F6Key{Input::Key::F6, 0x75};
inline constexpr GameKey EnterKey{Input::Key::Enter, 0x0d};

constexpr GameKey Letter(char letter)
{
    return {static_cast<Input::Key>(static_cast<int>(Input::Key::A) + (letter - 'A')),
            static_cast<std::uint8_t>(letter)};
}

constexpr GameKey Digit(int digit)
{
    return {static_cast<Input::Key>(static_cast<int>(Input::Key::Digit0) + digit),
            static_cast<std::uint8_t>('0' + digit)};
}

// 0x553520(vk).
GAME_API bool KeyEdge(GameUiState& ui, const Input::InputState& input, GameKey key);

// 0x553520 for the old windows' keys: the same latch in the step and when handling messages during the draw.
[[nodiscard]] GAME_API bool OldWindowKeyEdge(GameUiState& ui, const Input::InputState& input, std::uint8_t virtualKey);

// 0x650387 and 0x6503a4: 0x553520 of PgUp and PgDn, which the guild members list reads.
[[nodiscard]] GAME_API std::function<bool(std::uint8_t)> PageKeyEdges(GameUiState& ui, const Input::InputState& input);

// GetAsyncKeyState of an old list's arrows (0x47b0f0).
[[nodiscard]] GAME_API std::function<bool(std::uint8_t)> ArrowKeysDown(const Input::InputState& input);
} // namespace Client::Ui
