#pragma once

#include "Core/Expected.h"
#include "Events/EventWindowView.h"
#include "GameApi.h"
#include "Ui/Widget.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Kernel
{
struct LayoutBox;
} // namespace Client::Kernel

namespace Client::Ui
{
struct GameHudContext;
struct GameUiState;
class OpenWindowZones;
} // namespace Client::Ui

namespace Client::Events
{
struct EventsState;
} // namespace Client::Events

namespace Client::Events
{
// 0x78aba28 and 0x78aba2c, the NPC corner, from where the window's layout stands it.
void WriteTheNpcCorner(Ui::GameUiState& ui, const Kernel::LayoutBox& window);
// What the windows' turn reads and writes of the game, in its order and with its rand(), into the view; they draw
// nothing. A failed fill keeps the writes made before it.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheDevilSquare(Ui::GameHudContext& context,
                                                                            EventsState& events, EventNpcView& view);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheBloodCastle(Ui::GameHudContext& context, const EventsState& events, EventNpcView& view);
// Where row `row` of the layer's window is clicked and lights: the document's zone (`cuadro` for Devil Square and
// `puente` for Blood Castle) once it has drawn since the window opened, and until then the original's box.
[[nodiscard]] GAME_API Ui::Rect EventRowBox(const Ui::OpenWindowZones& zones, EventWindowLayer layer, std::size_t row);
// With 0x78abb00 other than 0. The title is the name the context's tables give NPC 236. The buttons light and press
// where the window's zones put them (ChipButtonBox, ConfirmBox, CloseBox).
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheChips(Ui::GameHudContext& context,
                                                                      const EventsState& events, EventChipView& view);
// The chips' window's boxes, in its zones once it has drawn since 94 opened it, and until then the original's: what the
// game counts as the window's (`ventana`), the type's button (`boton`, window 4's or the others'), the serial entry's
// confirm (`confirmar`) and the close button (`cerrar`), which counts from the inventory's corner.
[[nodiscard]] GAME_API Ui::Rect ChipWindowBox(const Ui::OpenWindowZones& zones);
[[nodiscard]] GAME_API Ui::Rect ChipButtonBox(const Ui::OpenWindowZones& zones, std::int32_t window);
[[nodiscard]] GAME_API Ui::Rect ConfirmBox(const Ui::OpenWindowZones& zones, std::int32_t inventoryY);
[[nodiscard]] GAME_API Ui::Rect CloseBox(const Ui::OpenWindowZones& zones, Ui::Point inventory);
// Where 3D item `item` (0 or 1) stands (`objeto`), or its original place.
[[nodiscard]] GAME_API Ui::Point ChipItemPlace(const Ui::OpenWindowZones& zones, int item);
} // namespace Client::Events
