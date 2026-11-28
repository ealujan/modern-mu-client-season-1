#pragma once

#include "GameApi.h"
#include "Tables/GateTable.h"

#include <cstddef>
#include <cstdint>
#include <optional>

// Gate.bmd's nine fields (05 § Gate.bmd), copied from the decrypted table.
namespace Client::Tables
{
struct GateRecord
{
    std::uint8_t flag = 0;
    std::uint8_t map = 0;
    std::uint8_t x1 = 0;
    std::uint8_t y1 = 0;
    std::uint8_t x2 = 0;
    std::uint8_t y2 = 0;
    std::uint8_t target = 0;
    std::uint8_t direction = 0;
    std::uint8_t level = 0;

    friend bool operator==(const GateRecord&, const GateRecord&) = default;
};

// The index is the gate number. Outside the table, std::nullopt.
[[nodiscard]] GAME_API std::optional<GateRecord> ReadGateRecord(const GateTable& table, std::size_t index);
} // namespace Client::Tables
