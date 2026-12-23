#include "Ui/ZenText.h"
#include "Render/PackedColor.h"

#include <cstdint>
#include <format>
#include <string>

namespace Client::Ui
{
std::string FormatZen(std::uint32_t zen)
{
    const std::uint32_t units = zen % 1000u;
    const std::uint32_t thousands = zen % 1000000u / 1000u;
    const std::uint32_t millions = zen % 1000000000u / 1000000u;
    if (zen >= 1000000000u)
        return std::format("{},{:03},{:03},{:03}", zen / 1000000000u, millions, thousands, units);
    if (zen >= 1000000u)
        return std::format("{},{:03},{:03}", millions, thousands, units);
    if (zen >= 1000u)
        return std::format("{},{:03}", thousands, units);
    return std::format("{}", units);
}

ZenKind ZenKindOf(std::uint32_t zen)
{
    if (zen >= 10000000u)
        return ZenKind::TenMillion;
    if (zen >= 1000000u)
        return ZenKind::Million;
    if (zen >= 100000u)
        return ZenKind::HundredThousand;
    return ZenKind::Little;
}

Render::PackedColor ZenColorOf(ZenKind kind)
{
    switch (kind)
    {
    case ZenKind::TenMillion:
        return Render::PackedColor{0xff0000ffu};
    case ZenKind::Million:
        return Render::PackedColor{0xff0096ffu};
    case ZenKind::HundredThousand:
        return Render::PackedColor{0xff18c900u};
    case ZenKind::Little:
        return Render::PackedColor{0xff96dcffu};
    }
    return Render::PackedColor{0xff96dcffu};
}

Render::PackedColor ZenColor(std::uint32_t zen)
{
    return ZenColorOf(ZenKindOf(zen));
}
} // namespace Client::Ui
