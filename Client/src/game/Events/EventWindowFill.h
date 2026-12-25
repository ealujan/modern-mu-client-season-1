#pragma once

#include "Core/Expected.h"
#include "Events/EventWindowView.h"
#include "GameApi.h"
#include "Ui/Widget.h"

#include <cstddef>
#include <string>

namespace Client::Ui
{
struct GameHudContext;
class OpenWindowZones;
} // namespace Client::Ui

namespace Client::Events
{
struct EventsState;
} // namespace Client::Events

namespace Client::Tables
{
struct TablesState;
} // namespace Client::Tables

namespace Client::Events
{
// What the windows' turn reads and writes of the game, in its order and with its rand(), into the view; they draw
// nothing. A failed fill keeps the writes made before it.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheDevilSquare(Ui::GameHudContext& context,
                                                                            EventsState& events, EventNpcView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheBloodCastle(Ui::GameHudContext& context, const EventsState& events, EventNpcView& view);
// Where row `row` of the layer's window is clicked and lights: the document's zone (`cuadro` for Devil Square and
// `puente` for Blood Castle) once it has drawn since the window opened, and until then the original's box.
[[nodiscard]] GAME_API Ui::Rect EventRowBox(const Ui::OpenWindowZones& zones, EventWindowLayer layer, std::size_t row);
// With 0x78abb00 other than 0. The title is the name `tables` gives NPC 236; without them, the context's.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheChips(Ui::GameHudContext& context, EventsState& events,
                                                                      EventChipView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheChips(Ui::GameHudContext& context,
                                                                      const EventsState& events,
                                                                      const Tables::TablesState& tables,
                                                                      EventChipView& view);
} // namespace Client::Events
