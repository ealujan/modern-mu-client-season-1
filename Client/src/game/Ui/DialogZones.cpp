#include "Ui/DialogZones.h"

#include "Ui/DialogView.h"
#include "Ui/Dialogs.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <cstdint>
#include <string_view>
#include <utility>

namespace Client::Ui
{
void DialogZones::Set(WindowZones zones)
{
    m_zones.Set(std::move(zones));
}

void DialogZones::Seen(std::uint32_t openings) const
{
    if (openings == m_openings)
        return;
    m_openings = openings;
    m_zones.Opened();
}

void DialogZones::Drawn() const
{
    m_zones.Drawn();
}

Rect DialogZones::ZoneOr(std::string_view zone, int index, Rect original) const
{
    return Ui::ZoneOr(m_zones, zone, index, original);
}

Rect ZoneOfTheOpeningOr(const DialogZones* zones, std::uint32_t openings, std::string_view zone, int index,
                        Rect original)
{
    if (zones == nullptr)
        return original;
    zones->Seen(openings);
    return zones->ZoneOr(zone, index, original);
}

Rect DialogZoneOr(const DialogPorts* ports, const DialogState& dialogs, std::string_view zone, int index, Rect original)
{
    return ZoneOfTheOpeningOr(ports != nullptr ? ports->zones : nullptr, dialogs.openings, zone, index, original);
}

Rect DialogZoneOr(const DialogPorts* ports, const DialogState& dialogs, const DialogPlace& place)
{
    return DialogZoneOr(ports, dialogs, place.zone, place.index, place.box);
}
} // namespace Client::Ui
