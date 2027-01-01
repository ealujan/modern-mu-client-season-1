#include "Platform/Sdl/InputEvents.h"

#include "Input/InputEvent.h"
#include "Input/Key.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

namespace Client::Platform::Sdl
{
namespace
{
using Input::InputEvent;
using Input::Key;
using Input::MouseButton;

// For the groups SDL and Key have in the same order (letters, digits and F keys).
Key KeyAfter(Key first, int offset)
{
    return static_cast<Key>(static_cast<int>(first) + offset);
}

// What KeyAfter assumes: each group in Key.h has SDL_scancode.h's length and order.
static_assert(static_cast<int>(Key::Z) - static_cast<int>(Key::A) == SDL_SCANCODE_Z - SDL_SCANCODE_A);
static_assert(static_cast<int>(Key::Digit9) - static_cast<int>(Key::Digit1) == SDL_SCANCODE_9 - SDL_SCANCODE_1);
static_assert(static_cast<int>(Key::F12) - static_cast<int>(Key::F1) == SDL_SCANCODE_F12 - SDL_SCANCODE_F1);

std::optional<MouseButton> ButtonFor(std::uint8_t button)
{
    switch (button)
    {
    case SDL_BUTTON_LEFT:
        return MouseButton::Left;
    case SDL_BUTTON_MIDDLE:
        return MouseButton::Middle;
    case SDL_BUTTON_RIGHT:
        return MouseButton::Right;
    default:
        return std::nullopt;
    }
}

// Repeated editing keys stay KeyDown so InputState attaches Shift/Ctrl without creating another physical edge or
// losing the order with SDL_TEXTINPUT.
std::optional<InputEvent> RepeatEventFor(SDL_Scancode scancode)
{
    switch (scancode)
    {
    case SDL_SCANCODE_BACKSPACE:
        return InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::Backspace, .repeat = true};
    case SDL_SCANCODE_TAB:
        return InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::Tab, .repeat = true};
    case SDL_SCANCODE_RETURN:
        return InputEvent{.kind = InputEvent::Kind::KeyDown, .key = Key::Enter, .repeat = true};
    default:
        const auto key = KeyFor(scancode);
        if (!key || (*key != Key::Up && *key != Key::Down && *key != Key::Left && *key != Key::Right &&
                     *key != Key::Home && *key != Key::End && *key != Key::Delete))
        {
            return std::nullopt;
        }
        return InputEvent{.kind = InputEvent::Kind::KeyDown, .key = *key, .repeat = true};
    }
}

struct KeypadKey
{
    SDL_Scancode keypad;
    SDL_Scancode key;
};

// What the keypad does with NumLock off.
constexpr std::array<KeypadKey, 9> KeypadMoves{{
    {SDL_SCANCODE_KP_8, SDL_SCANCODE_UP},
    {SDL_SCANCODE_KP_2, SDL_SCANCODE_DOWN},
    {SDL_SCANCODE_KP_4, SDL_SCANCODE_LEFT},
    {SDL_SCANCODE_KP_6, SDL_SCANCODE_RIGHT},
    {SDL_SCANCODE_KP_7, SDL_SCANCODE_HOME},
    {SDL_SCANCODE_KP_1, SDL_SCANCODE_END},
    {SDL_SCANCODE_KP_9, SDL_SCANCODE_PAGEUP},
    {SDL_SCANCODE_KP_3, SDL_SCANCODE_PAGEDOWN},
    {SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_DELETE},
}};

// The key that a keypad key stands for, as Windows gives it to the original: Enter always and, with NumLock off, the
// arrows and their neighbors. A release counts with any NumLock, which may have changed with the key down.
SDL_Scancode WithoutTheKeypad(const SDL_KeyboardEvent& key, InputEvent::Kind kind)
{
    if (key.scancode == SDL_SCANCODE_KP_ENTER)
    {
        return SDL_SCANCODE_RETURN;
    }
    const auto move = std::ranges::find(KeypadMoves, key.scancode, &KeypadKey::keypad);
    const bool moves = (key.mod & SDL_KMOD_NUM) == 0 || kind == InputEvent::Kind::KeyUp;
    return move != KeypadMoves.end() && moves ? move->key : key.scancode;
}

std::optional<InputEvent> KeyEventFor(const SDL_KeyboardEvent& key, InputEvent::Kind kind)
{
    const SDL_Scancode scancode = WithoutTheKeypad(key, kind);
    if (key.repeat)
    {
        return kind == InputEvent::Kind::KeyDown ? RepeatEventFor(scancode) : std::nullopt;
    }
    const auto mapped = KeyFor(scancode);
    if (!mapped)
    {
        return std::nullopt;
    }
    return InputEvent{.kind = kind, .key = *mapped};
}

std::optional<InputEvent> ButtonEventFor(const SDL_MouseButtonEvent& button, InputEvent::Kind kind)
{
    const auto mapped = ButtonFor(button.button);
    if (!mapped)
    {
        return std::nullopt;
    }
    // CS_DBLCLKS replaces every second DOWN with DBLCLK; clicks == 0 keeps ordinary synthetic events.
    const bool doubleClick = kind == InputEvent::Kind::ButtonDown && *mapped == MouseButton::Left &&
                             button.clicks != 0 && button.clicks % 2 == 0;
    return InputEvent{.kind = doubleClick ? InputEvent::Kind::ButtonDoubleClick : kind, .button = *mapped};
}

std::optional<InputEvent> MotionEventFor(const SDL_MouseMotionEvent& motion, float pixelDensity)
{
    const float density = pixelDensity > 0.0f && std::isfinite(pixelDensity) ? pixelDensity : 1.0f;
    return InputEvent{.kind = InputEvent::Kind::Motion, .x = motion.x * density, .y = motion.y * density};
}

std::optional<InputEvent> TextEventFor(const SDL_TextInputEvent& text)
{
    if (text.text == nullptr || text.text[0] == '\0')
    {
        return std::nullopt;
    }
    InputEvent event{.kind = InputEvent::Kind::Text};
    event.text = std::string{text.text};
    return event;
}

InputEvent CompositionEventFor(const SDL_TextEditingEvent& editing)
{
    return InputEvent{.kind = InputEvent::Kind::Composition,
                      .text = editing.text == nullptr ? std::string{} : std::string{editing.text},
                      .compositionStart = editing.start,
                      .compositionLength = editing.length};
}

std::optional<InputEvent> WheelEventFor(const SDL_MouseWheelEvent& wheel)
{
    // Negating int32's minimum is UB; nobody turns that far in one event.
    if (wheel.integer_y == std::numeric_limits<std::int32_t>::min())
    {
        return std::nullopt;
    }
    const std::int32_t notches = wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -wheel.integer_y : wheel.integer_y;
    if (notches == 0)
    {
        return std::nullopt;
    }
    return InputEvent{.kind = InputEvent::Kind::Wheel, .wheel = static_cast<float>(notches)};
}
struct NamedKey
{
    SDL_Scancode scancode;
    Key key;
};

constexpr std::array<NamedKey, 22> NamedKeys{{
    {SDL_SCANCODE_0, Key::Digit0},
    {SDL_SCANCODE_ESCAPE, Key::Escape},
    {SDL_SCANCODE_RETURN, Key::Enter},
    {SDL_SCANCODE_PAGEUP, Key::PageUp},
    {SDL_SCANCODE_PAGEDOWN, Key::PageDown},
    {SDL_SCANCODE_SPACE, Key::Space},
    {SDL_SCANCODE_PRINTSCREEN, Key::PrintScreen},
    {SDL_SCANCODE_UP, Key::Up},
    {SDL_SCANCODE_DOWN, Key::Down},
    {SDL_SCANCODE_LEFT, Key::Left},
    {SDL_SCANCODE_RIGHT, Key::Right},
    {SDL_SCANCODE_HOME, Key::Home},
    {SDL_SCANCODE_END, Key::End},
    {SDL_SCANCODE_DELETE, Key::Delete},
    {SDL_SCANCODE_TAB, Key::Tab},
    {SDL_SCANCODE_BACKSPACE, Key::Backspace},
    {SDL_SCANCODE_LSHIFT, Key::ShiftLeft},
    {SDL_SCANCODE_RSHIFT, Key::ShiftRight},
    {SDL_SCANCODE_LCTRL, Key::CtrlLeft},
    {SDL_SCANCODE_RCTRL, Key::CtrlRight},
    {SDL_SCANCODE_LALT, Key::AltLeft},
    {SDL_SCANCODE_RALT, Key::AltRight},
}};
} // namespace

std::optional<Input::Key> KeyFor(SDL_Scancode scancode)
{
    // SDL has A to Z, the digits 1 to 9 and then 0, and F1 to F12, each group contiguous (SDL_scancode.h).
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z)
    {
        return KeyAfter(Key::A, scancode - SDL_SCANCODE_A);
    }
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9)
    {
        return KeyAfter(Key::Digit1, scancode - SDL_SCANCODE_1);
    }
    if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12)
    {
        return KeyAfter(Key::F1, scancode - SDL_SCANCODE_F1);
    }
    const auto named = std::ranges::find(NamedKeys, scancode, &NamedKey::scancode);
    if (named == NamedKeys.end())
    {
        return std::nullopt;
    }
    return named->key;
}

std::optional<Input::InputEvent> InputEventFor(const SDL_Event& event, float pixelDensity)
{
    switch (event.type)
    {
    case SDL_EVENT_KEY_DOWN:
        return KeyEventFor(event.key, InputEvent::Kind::KeyDown);
    case SDL_EVENT_KEY_UP:
        return KeyEventFor(event.key, InputEvent::Kind::KeyUp);
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return ButtonEventFor(event.button, InputEvent::Kind::ButtonDown);
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return ButtonEventFor(event.button, InputEvent::Kind::ButtonUp);
    case SDL_EVENT_MOUSE_WHEEL:
        return WheelEventFor(event.wheel);
    case SDL_EVENT_MOUSE_MOTION:
        return MotionEventFor(event.motion, pixelDensity);
    case SDL_EVENT_TEXT_INPUT:
        return TextEventFor(event.text);
    case SDL_EVENT_TEXT_EDITING:
        return CompositionEventFor(event.edit);
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        return InputEvent{.kind = InputEvent::Kind::FocusLost};
    default:
        return std::nullopt;
    }
}
} // namespace Client::Platform::Sdl
