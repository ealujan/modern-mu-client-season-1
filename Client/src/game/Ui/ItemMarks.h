#pragma once

#include "GameApi.h"
#include "Kernel/ItemState.h"
#include "Render/SpriteVertex.h"

#include <cstdint>
#include <optional>

// The colour an item's window slot or cell is drawn in (0x5e22d0, SetWarningColor), as a kind: a skin colours the kinds
// and the game does not hand it a colour (interface step 6).
namespace Client::Ui
{
// SetWarningColor's colours as kinds: the item's warning (+0x44) 0 is Normal, 1 Grey, 2 Over, 3 and 99 Refused, 4
// Jewel, 5 Worn, 6 VeryWorn, 7 NearlyBroken and 8 Broken.
enum class ItemMark : std::uint8_t
{
    Normal,
    Grey,
    Over,
    Refused,
    Jewel,
    Worn,
    VeryWorn,
    NearlyBroken,
    Broken,
};

// The kind of a warning, or none for a warning SetWarningColor leaves alone (9 to 98 and 100 to 255): the colour stays
// the one in effect.
[[nodiscard]] GAME_API std::optional<ItemMark> ItemMarkOfWarning(std::uint8_t warning);

// The item's mark, or `inEffect` for a warning SetWarningColor leaves alone.
[[nodiscard]] GAME_API ItemMark ItemMarkOf(const Kernel::ItemState& item, ItemMark inEffect);

// The colour SetWarningColor sets for a kind.
[[nodiscard]] GAME_API Render::Color ItemMarkColor(ItemMark mark);
} // namespace Client::Ui
