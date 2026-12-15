#include "Ui/WindowZones.h"

#include "Ui/Widget.h"

#include <optional>
#include <string_view>

namespace Client::Ui
{
Rect ZoneOr(const WindowZones& zones, std::string_view zone, int index, Rect original)
{
    if (!zones)
    {
        return original;
    }
    return zones(zone, index).value_or(original);
}
} // namespace Client::Ui
