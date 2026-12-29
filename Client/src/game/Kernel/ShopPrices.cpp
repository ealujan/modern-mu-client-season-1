#include "Kernel/ShopPrices.h"

#include "Kernel/ItemState.h"
#include "Kernel/PersonalShopState.h"

#include <cstdint>
#include <map>
#include <optional>

namespace Client::Kernel
{
namespace
{
// 0x5b2f9f: the cell's place in the price maps, column (D+0x42) + row (D+0x43) · 8 + 0x4c.
constexpr std::int32_t ShopColumns = 8;
constexpr std::int32_t FirstShopPlace = 0x4c;
} // namespace

std::optional<std::int32_t> ShopPriceOf(const PersonalShopState& shops, const ItemState& item)
{
    if (!shops.pricesBuilt || (shops.mode != OwnShopView && shops.mode != OtherShopView))
        return std::nullopt;
    const std::map<std::int32_t, std::int32_t>& prices =
        shops.mode == OwnShopView ? shops.ownPrices : shops.otherPrices;
    // map::find via lower_bound (0x5f8260).
    const auto found = prices.find(item.gridColumn + item.gridRow * ShopColumns + FirstShopPlace);
    if (found == prices.end())
        return std::nullopt;
    return found->second;
}
} // namespace Client::Kernel
