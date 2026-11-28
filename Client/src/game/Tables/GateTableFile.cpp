#include "Tables/GateTableFile.h"

#include "Core/Expected.h"
#include "Crypto/Xor3.h"
#include "Data/DataError.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Client::Tables
{
Core::Expected<GateTableFile, Data::DataError> ReadGateTableFile(std::span<const std::byte> file)
{
    const auto table = LoadGateTable(file);
    if (!table.HasValue())
    {
        return Core::Unexpected(table.Error());
    }
    GateTableFile gates;
    for (std::size_t gate = 0; gate < GateCount; ++gate)
    {
        const std::optional<GateRecord> record = ReadGateRecord(table.Value(), gate);
        gates.gates[gate] = record.value_or(GateRecord{});
    }
    const std::span<const std::byte> tail = file.subspan(GateTableSize);
    gates.tail.assign(tail.begin(), tail.end());
    return gates;
}

std::vector<std::byte> WriteGateTableFile(const GateTableFile& gates)
{
    std::vector<std::byte> file;
    file.reserve(GateTableSize + gates.tail.size());
    for (const GateRecord& gate : gates.gates)
    {
        const std::array<std::uint8_t, GateRecordSize> fields{
            gate.flag, gate.map, gate.x1, gate.y1, gate.x2, gate.y2, gate.target, gate.direction, gate.level};
        std::array<std::byte, GateRecordSize> record{};
        for (std::size_t field = 0; field < GateRecordSize; ++field)
        {
            record[field] = std::byte{fields[field]};
        }
        Crypto::Xor3(record);
        file.insert(file.end(), record.begin(), record.end());
    }
    file.insert(file.end(), gates.tail.begin(), gates.tail.end());
    return file;
}
} // namespace Client::Tables
