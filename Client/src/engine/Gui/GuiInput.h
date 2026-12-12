#pragma once

#include "Input/InputState.h"
#include "Input/Key.h"

#include <RmlUi/Core/Input.h>

// The client's keys and buttons as RmlUi names them.
namespace Client::Gui
{
// KI_UNKNOWN for a key RmlUi has no name for: the logical Shift, Ctrl and Alt (Platform sends their sides) and Count.
[[nodiscard]] Rml::Input::KeyIdentifier KeyIdentifierOf(Input::Key key);
// RmlUi's KM_ flags: Shift, Ctrl and Alt down in `input`.
[[nodiscard]] int ModifiersOf(const Input::InputState& input);
// RmlUi's button index: left 0, right 1, middle 2.
[[nodiscard]] int ButtonIndexOf(Input::MouseButton button);
} // namespace Client::Gui
