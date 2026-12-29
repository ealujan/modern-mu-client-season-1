#pragma once

#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Tables/GameData.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

// The warehouse keypad's states (shop Task 12, data/shop/teclado/) and their drawing.
namespace Client::Tests
{
// The original's click boxes, on the Hud canvas, written here and not read from the layout: the keys 0 to 9, erase,
// OK and cancel. The keys are drawn 4 units lower than they are clicked in the first row and 2 in the second (Q-C923).
inline constexpr std::array<Kernel::LayoutBox, 13> KeyBoxes{{{223, 150, 32, 32},
                                                             {263, 150, 32, 32},
                                                             {303, 150, 32, 32},
                                                             {343, 150, 32, 32},
                                                             {383, 150, 32, 32},
                                                             {223, 190, 32, 32},
                                                             {263, 190, 32, 32},
                                                             {303, 190, 32, 32},
                                                             {343, 190, 32, 32},
                                                             {383, 190, 32, 32},
                                                             {223, 230, 32, 32},
                                                             {265, 235, 70, 21},
                                                             {343, 235, 70, 21}}};
inline constexpr std::size_t EraseKey = 10;
inline constexpr std::size_t OkKey = 11;
inline constexpr std::size_t CancelKey = 12;

// "tecla-N", "borrar", "aceptar" or "cancelar".
[[nodiscard]] std::string KeyName(std::size_t key);
[[nodiscard]] Ui::Point MiddleOfKey(std::size_t key);

struct KeypadState
{
    std::string name;
    std::function<void(ShopScene&)> setUp;
    // The state it must equal, when the code cannot tell them apart.
    std::string sameAs{};
};

[[nodiscard]] std::vector<KeypadState> KeypadStates();

struct KeypadDrawing
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff in{};
    BatchHandOff out{};
    std::string after;
};

// Stage 30 over the state, on the Hud canvas, from the batch a real frame hands to it: white, Alpha and the alpha test
// (KeypadFrameTest pins it).
[[nodiscard]] KeypadDrawing DrawTheKeypadState(const Tables::GameData& data, const KeypadState& state,
                                               Core::PixelSize screen);
} // namespace Client::Tests
