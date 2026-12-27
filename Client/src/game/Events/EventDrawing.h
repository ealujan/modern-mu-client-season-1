#pragma once

#include "Core/Expected.h"
#include "Crt/OriginalFormat.h"
#include "GameApi.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Ui
{
struct DialogRowView;
struct GameHudContext;
} // namespace Client::Ui

// CL9 milestone 11, phase 2: the results boxes of the events (06 § Los eventos), *static*: there is no GL trace of any
// of them; what the VM has to confirm is in 08 (P-C294). The event notices are EventNoticeFill.h.
namespace Client::Events
{
struct EventMapObject;

// The original's formats into a stack buffer of `buffer` bytes: a text that does not fit stops.
[[nodiscard]] Core::Expected<std::string, std::string> FormattedInBuffer(Crt::FormatFunction function,
                                                                         std::string_view format,
                                                                         std::span<const Crt::FormatArgument> arguments,
                                                                         std::size_t buffer, std::string_view where);
// The same with Text.bmd's `index` as the format.
[[nodiscard]] Core::Expected<std::string, std::string>
FormattedTextInBuffer(const Ui::GameHudContext& context, Crt::FormatFunction function, std::size_t index,
                      std::span<const Crt::FormatArgument> arguments, std::size_t buffer, std::string_view where);

// 0x632a2b: the event object's method +0x10 with box 0x8b, 0x97 or 0x9b, by its type and not by the box: the results
// of Devil Square (0x40bdd0, the ranking of +0x24 records of +0x2c), Blood Castle (0x40c440) and Chaos Castle
// (0x405220), with the record of +0x2c (+0x38, +0x3c and +0x40) and +0x24.
// The texts go as rows of the dialog view, in their order, with the writes of drawing them.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheEventBoxRows(Ui::GameHudContext& context, const EventMapObject& event, std::vector<Ui::DialogRowView>& rows);
} // namespace Client::Events
