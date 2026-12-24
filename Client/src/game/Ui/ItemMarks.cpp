#include "Ui/ItemMarks.h"

#include "Kernel/ItemState.h"
#include "Render/SpriteVertex.h"

#include <cstdint>
#include <optional>

namespace Client::Ui
{
std::optional<ItemMark> ItemMarkOfWarning(std::uint8_t warning)
{
    switch (warning)
    {
    case 0:
        return ItemMark::Normal;
    case 1:
        return ItemMark::Grey;
    case 2:
        return ItemMark::Over;
    case 3:
    case 99:
        return ItemMark::Refused;
    case 4:
        return ItemMark::Jewel;
    case 5:
        return ItemMark::Worn;
    case 6:
        return ItemMark::VeryWorn;
    case 7:
        return ItemMark::NearlyBroken;
    case 8:
        return ItemMark::Broken;
    default:
        return std::nullopt;
    }
}

ItemMark ItemMarkOf(const Kernel::ItemState& item, ItemMark inEffect)
{
    return ItemMarkOfWarning(item.warning).value_or(inEffect);
}

Render::Color ItemMarkColor(ItemMark mark)
{
    switch (mark)
    {
    case ItemMark::Normal:
        return Render::Color{1.0f, 1.0f, 1.0f, 1.0f};
    case ItemMark::Grey:
        return Render::Color{0.8f, 0.8f, 0.8f, 1.0f};
    case ItemMark::Over:
        return Render::Color{0.6f, 0.7f, 1.0f, 1.0f};
    case ItemMark::Refused:
        return Render::Color{1.0f, 0.2f, 0.1f, 1.0f};
    case ItemMark::Jewel:
        return Render::Color{0.5f, 1.0f, 0.6f, 1.0f};
    case ItemMark::Worn:
        return Render::Color{0.8f, 0.7f, 0.0f, 1.0f};
    case ItemMark::VeryWorn:
        return Render::Color{0.8f, 0.5f, 0.0f, 1.0f};
    case ItemMark::NearlyBroken:
        return Render::Color{0.8f, 0.3f, 0.3f, 1.0f};
    case ItemMark::Broken:
        return Render::Color{1.0f, 0.0f, 0.0f, 1.0f};
    }
    return Render::Color{1.0f, 1.0f, 1.0f, 1.0f};
}
} // namespace Client::Ui
