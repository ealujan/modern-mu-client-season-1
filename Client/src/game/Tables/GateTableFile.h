#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "GameApi.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

// Gate.bmd whole, for writing it back: the 256 records and the bytes after them, each record under its own XOR3 as
// the loader (0x54a360) decrypts it. main.exe has no writer. LoadGateTable makes the game's view.
namespace Client::Tables
{
struct GateTableFile
{
    std::array<GateRecord, GateCount> gates{};
    std::vector<std::byte> tail;
};

// Below GateTableSize: DataError::FileTooShort.
GAME_API Core::Expected<GateTableFile, Data::DataError> ReadGateTableFile(std::span<const std::byte> file);

[[nodiscard]] GAME_API std::vector<std::byte> WriteGateTableFile(const GateTableFile& gates);
} // namespace Client::Tables
