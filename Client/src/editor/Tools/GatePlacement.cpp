#include "Tools/GatePlacement.h"

#include "Core/Expected.h"
#include "Document/Command.h"
#include "Document/GateCommands.h"
#include "ServerData/GateFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"
#include "Tools/Brush.h"
#include "Tools/Edits.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace Client::Tools
{
namespace
{
using Document::GateSides;
using ServerData::ServerGate;
using Tables::GateRecord;

bool FitsInAByte(const ServerGate& gate)
{
    const std::array fields{gate.number, gate.flag, gate.map,    gate.x1,        gate.y1,
                            gate.x2,     gate.y2,   gate.target, gate.direction, gate.level};
    return std::ranges::all_of(fields, [](int value) { return std::in_range<std::uint8_t>(value); });
}

GateRecord ClientGate(const ServerGate& gate)
{
    return {static_cast<std::uint8_t>(gate.flag),   static_cast<std::uint8_t>(gate.map),
            static_cast<std::uint8_t>(gate.x1),     static_cast<std::uint8_t>(gate.y1),
            static_cast<std::uint8_t>(gate.x2),     static_cast<std::uint8_t>(gate.y2),
            static_cast<std::uint8_t>(gate.target), static_cast<std::uint8_t>(gate.direction),
            static_cast<std::uint8_t>(gate.level)};
}

template <typename Gate> bool MoveRectangle(Gate& gate, int dx, int dy)
{
    const auto x1 = static_cast<std::int64_t>(gate.x1) + dx;
    const auto y1 = static_cast<std::int64_t>(gate.y1) + dy;
    const auto x2 = static_cast<std::int64_t>(gate.x2) + dx;
    const auto y2 = static_cast<std::int64_t>(gate.y2) + dy;
    if (!std::in_range<std::uint8_t>(x1) || !std::in_range<std::uint8_t>(y1) || !std::in_range<std::uint8_t>(x2) ||
        !std::in_range<std::uint8_t>(y2))
    {
        return false;
    }
    gate.x1 = static_cast<decltype(gate.x1)>(x1);
    gate.y1 = static_cast<decltype(gate.y1)>(y1);
    gate.x2 = static_cast<decltype(gate.x2)>(x2);
    gate.y2 = static_cast<decltype(gate.y2)>(y2);
    return true;
}
} // namespace

std::optional<int> FreeGateNumber(const Document::DocumentState& state)
{
    for (int number = 1; number < static_cast<int>(Tables::GateCount); ++number)
    {
        const GateSides sides = Document::GateOf(state, number);
        if (!sides.server && !sides.client)
        {
            return number;
        }
    }
    return std::nullopt;
}

ToolResult PlaceGate(const Document::DocumentState&, const ServerGate& gate)
{
    if (!FitsInAByte(gate))
    {
        return Core::Unexpected(ToolError::InvalidValue);
    }
    return std::unique_ptr<Document::Command>(
        std::make_unique<Document::SetGate>(gate.number, GateSides{gate, ClientGate(gate)}));
}

ToolResult MoveGate(const Document::DocumentState& state, int number, int dx, int dy)
{
    GateSides moved = Document::GateOf(state, number);
    if ((moved.server && !MoveRectangle(*moved.server, dx, dy)) ||
        (moved.client && !MoveRectangle(*moved.client, dx, dy)))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    return EditGate(state, number, std::move(moved));
}

ToolResult DeleteGate(const Document::DocumentState& state, int number)
{
    return EditGate(state, number, GateSides{});
}
} // namespace Client::Tools
