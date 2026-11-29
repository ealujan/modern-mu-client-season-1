#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "ServerData/ScriptRows.h"

#include <cstddef>
#include <span>
#include <vector>

// The GameServer's gate.txt, as CGateC::Load (0x490d80) reads it: a gate is the ten numbers that start with a number
// at the top level. Every byte a write does not change stays as it was.
namespace Client::ServerData
{
// In the file's order.
struct ServerGate
{
    int number = 0;
    int flag = 0;
    int map = 0;
    int x1 = 0;
    int y1 = 0;
    int x2 = 0;
    int y2 = 0;
    int target = 0;
    int direction = 0;
    int level = 0;

    friend bool operator==(const ServerGate&, const ServerGate&) = default;
};

class GateFile
{
public:
    // DataError::InvalidData from TokenizeServerScript, and for a gate number outside 0 to 255 (the GameServer
    // indexes its 256-entry tables with it), a gate cut short, a token other than a number among its ten, and a
    // gate that shares its line with another token. The other values are not checked.
    static Core::Expected<GateFile, Data::DataError> Read(std::span<const std::byte> file);

    [[nodiscard]] const std::vector<ServerGate>& Gates() const;

    // An index out of range is a programming error. A new first gate goes on the line before the first one.
    void SetGate(std::size_t index, const ServerGate& gate);
    void InsertGate(std::size_t index, const ServerGate& gate);
    ScriptRow EraseGate(std::size_t index);
    // Puts back a row EraseGate gave, with its line.
    void RestoreGate(std::size_t index, ScriptRow row);

    [[nodiscard]] std::vector<std::byte> Write() const;

private:
    explicit GateFile(std::span<const std::byte> file);

    std::vector<ServerGate> m_gates;
    ScriptRows m_rows;
};
} // namespace Client::ServerData
