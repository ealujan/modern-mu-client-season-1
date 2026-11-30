#include "Ui/GameKeys.h"

#include "Input/InputState.h"
#include "Ui/GameUiState.h"

#include <array>
#include <cstdint>
#include <functional>

namespace Client::Ui
{
namespace
{
// The five keys the old windows read with 0x553520 (Esc, F5, F6, Enter and the F of the friends one, 0x4a2f70).
// The siege panel also queries 0x553520(9) at 0x40f6e8; it shares the latch with the rest of the UI.
constexpr std::array<GameKey, 6> OldWindowEdgeKeys{EscapeKey, F5Key, F6Key, EnterKey, Letter('F'), TabKey};

// The two keys the old windows read down with GetAsyncKeyState (the lists' arrows, 0x47b0f0).
constexpr std::array<GameKey, 2> OldWindowDownKeys{UpKey, DownKey};
} // namespace

bool KeyEdge(GameUiState& ui, const Input::InputState& input, GameKey key)
{
    return LatchTheKey(ui.keyLatches[key.virtualKey], input.IsDown(key.key));
}

bool OldWindowKeyEdge(GameUiState& ui, const Input::InputState& input, std::uint8_t virtualKey)
{
    for (const GameKey& key : OldWindowEdgeKeys)
    {
        if (key.virtualKey == virtualKey)
            return KeyEdge(ui, input, key);
    }
    return false;
}

std::function<bool(std::uint8_t)> PageKeyEdges(GameUiState& ui, const Input::InputState& input)
{
    return [ui = &ui, input = &input](std::uint8_t virtualKey)
    {
        if (virtualKey == PageUpKey.virtualKey)
            return KeyEdge(*ui, *input, PageUpKey);
        if (virtualKey == PageDownKey.virtualKey)
            return KeyEdge(*ui, *input, PageDownKey);
        return false;
    };
}

std::function<bool(std::uint8_t)> ArrowKeysDown(const Input::InputState& input)
{
    return [input = &input](std::uint8_t virtualKey)
    {
        for (const GameKey& key : OldWindowDownKeys)
        {
            if (key.virtualKey == virtualKey)
                return input->IsDown(key.key);
        }
        return false;
    };
}
} // namespace Client::Ui
