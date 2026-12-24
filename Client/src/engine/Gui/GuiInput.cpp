#include "Gui/GuiInput.h"

#include "Input/InputState.h"
#include "Input/Key.h"

#include <RmlUi/Core/Input.h>

#include <array>
#include <utility>

namespace Client::Gui
{
namespace
{
using Input::Key;
using Rml::Input::KeyIdentifier;

constexpr std::array<std::pair<Key, KeyIdentifier>, 21> NamedKeys{{
    {Key::Escape, KeyIdentifier::KI_ESCAPE},
    {Key::Enter, KeyIdentifier::KI_RETURN},
    {Key::PageUp, KeyIdentifier::KI_PRIOR},
    {Key::PageDown, KeyIdentifier::KI_NEXT},
    {Key::Space, KeyIdentifier::KI_SPACE},
    {Key::PrintScreen, KeyIdentifier::KI_SNAPSHOT},
    {Key::Up, KeyIdentifier::KI_UP},
    {Key::Down, KeyIdentifier::KI_DOWN},
    {Key::Left, KeyIdentifier::KI_LEFT},
    {Key::Right, KeyIdentifier::KI_RIGHT},
    {Key::Home, KeyIdentifier::KI_HOME},
    {Key::End, KeyIdentifier::KI_END},
    {Key::Delete, KeyIdentifier::KI_DELETE},
    {Key::Tab, KeyIdentifier::KI_TAB},
    {Key::Backspace, KeyIdentifier::KI_BACK},
    {Key::ShiftLeft, KeyIdentifier::KI_LSHIFT},
    {Key::ShiftRight, KeyIdentifier::KI_RSHIFT},
    {Key::CtrlLeft, KeyIdentifier::KI_LCONTROL},
    {Key::CtrlRight, KeyIdentifier::KI_RCONTROL},
    {Key::AltLeft, KeyIdentifier::KI_LMENU},
    {Key::AltRight, KeyIdentifier::KI_RMENU},
}};

// The keys that come in a row on both sides: digits, letters and F1 to F12.
struct KeyRun
{
    Key first;
    Key last;
    KeyIdentifier firstIdentifier;
};

constexpr std::array<KeyRun, 3> KeyRuns{{
    {Key::Digit0, Key::Digit9, KeyIdentifier::KI_0},
    {Key::A, Key::Z, KeyIdentifier::KI_A},
    {Key::F1, Key::F12, KeyIdentifier::KI_F1},
}};

// Context::ProcessMouseButtonDown's indices.
constexpr int LeftButtonIndex = 0;
constexpr int RightButtonIndex = 1;
constexpr int MiddleButtonIndex = 2;
} // namespace

KeyIdentifier KeyIdentifierOf(Key key)
{
    for (const auto& [named, identifier] : NamedKeys)
    {
        if (named == key)
        {
            return identifier;
        }
    }
    for (const KeyRun& run : KeyRuns)
    {
        if (key >= run.first && key <= run.last)
        {
            return static_cast<KeyIdentifier>(static_cast<int>(run.firstIdentifier) + static_cast<int>(key) -
                                              static_cast<int>(run.first));
        }
    }
    return KeyIdentifier::KI_UNKNOWN;
}

int ModifiersOf(const Input::InputState& input)
{
    int modifiers = 0;
    if (input.IsDown(Key::Ctrl))
    {
        modifiers |= Rml::Input::KM_CTRL;
    }
    if (input.IsDown(Key::Shift))
    {
        modifiers |= Rml::Input::KM_SHIFT;
    }
    if (input.IsDown(Key::Alt))
    {
        modifiers |= Rml::Input::KM_ALT;
    }
    return modifiers;
}

int ButtonIndexOf(Input::MouseButton button)
{
    switch (button)
    {
    case Input::MouseButton::Left:
        return LeftButtonIndex;
    case Input::MouseButton::Right:
        return RightButtonIndex;
    case Input::MouseButton::Middle:
        return MiddleButtonIndex;
    }
    return LeftButtonIndex;
}
} // namespace Client::Gui
