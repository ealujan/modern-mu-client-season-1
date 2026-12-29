#pragma once

#include "GameApi.h"
#include "Kernel/ItemState.h"
#include "Kernel/PersonalShopState.h"

#include <cstdint>
#include <optional>

namespace Client::Kernel
{
// 0x5b2f99..0x5b2ff3: the price of `item`, by its cell, in the open personal shop: the own one's map (0x7245e4, with
// 0x6c931c at 1) or another's (0x7245e0, at 2). With no map yet, with no shop or without the place, nothing.
[[nodiscard]] GAME_API std::optional<std::int32_t> ShopPriceOf(const PersonalShopState& shops, const ItemState& item);
} // namespace Client::Kernel
