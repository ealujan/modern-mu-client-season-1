#include "Ui/WindowZones.h"

#include "Ui/Widget.h"

#include <optional>
#include <utility>
#include <string_view>

namespace Client::Ui
{
void OpenWindowZones::Set(WindowZones zones)
{
    m_zones = std::move(zones);
}

void OpenWindowZones::Opened()
{
    m_drawn = false;
}

void OpenWindowZones::Drawn() const
{
    m_drawn = true;
}

bool OpenWindowZones::IsDrawn() const
{
    return m_drawn;
}

std::optional<Rect> OpenWindowZones::operator()(std::string_view zone, int index) const
{
    if (!m_drawn || !m_zones)
    {
        return std::nullopt;
    }
    return m_zones(zone, index);
}

Rect ZoneOr(const OpenWindowZones& zones, std::string_view zone, int index, Rect original)
{
    return zones(zone, index).value_or(original);
}

Rect ZoneOr(const WindowZones& zones, std::string_view zone, int index, Rect original)
{
    if (!zones)
    {
        return original;
    }
    return zones(zone, index).value_or(original);
}
} // namespace Client::Ui
