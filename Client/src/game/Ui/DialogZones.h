#pragma once

#include "GameApi.h"
#include "Ui/WindowZones.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <string_view>

// Where a dialog's document put its clickable places (interface step 6, family 7): a skin may move a button and the
// click follows it.
namespace Client::Ui
{
struct DialogPlace;
struct DialogPorts;
struct DialogState;

// The zones in the steps' units (640 × 480), from the document's first draw after each opening; the original's box
// before (OpenWindowZones' rule). An opening is a change of the counter the holder passes (DialogState::openings).
class GAME_API DialogZones
{
public:
    // The scene, once the documents are open.
    void Set(WindowZones zones);
    // The step and the fill, before they ask.
    void Seen(std::uint32_t openings) const;
    // At the document's draw.
    void Drawn() const;
    // The zone `zone` (`index`, -1 for a single one), or `original`.
    [[nodiscard]] Rect ZoneOr(std::string_view zone, int index, Rect original) const;

private:
    mutable OpenWindowZones m_zones;
    mutable std::uint32_t m_openings = 0;
};

// The zone of the piece opened `openings` times, or `original` without zones.
[[nodiscard]] GAME_API Rect ZoneOfTheOpeningOr(const DialogZones* zones, std::uint32_t openings, std::string_view zone,
                                               int index, Rect original);
// The open dialog's zone, or `original` without ports or zones.
[[nodiscard]] GAME_API Rect DialogZoneOr(const DialogPorts* ports, const DialogState& dialogs, std::string_view zone,
                                         int index, Rect original);
// The same for a place of the mix, whose box is the original's.
[[nodiscard]] GAME_API Rect DialogZoneOr(const DialogPorts* ports, const DialogState& dialogs,
                                         const DialogPlace& place);
} // namespace Client::Ui
