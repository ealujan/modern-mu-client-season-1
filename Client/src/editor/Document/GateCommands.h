#pragma once

#include "Document/Command.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "ServerData/ScriptRows.h"
#include "Tables/GateRecord.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// A gate is a number with a row in gate.txt and a record in Gate.bmd; either side may be missing.
namespace Client::Document
{
struct GateSides
{
    std::optional<ServerData::ServerGate> server;
    // A record of nine zeros is none.
    std::optional<Tables::GateRecord> client;

    friend bool operator==(const GateSides&, const GateSides&) = default;
};

// The server side is the first row with that number.
[[nodiscard]] GateSides GateOf(const DocumentState& state, int number);

// Makes gate `number` be `after` on both sides: a side that appears is inserted, on the server after the last gate
// with a lower number; one that goes is erased, its row kept; one that stays is set. `number` is inside Gate.bmd's
// table, and so is the server row's own number.
class SetGate final : public Command
{
public:
    SetGate(int number, GateSides after);

    DocumentChange Apply(DocumentState& state) override;
    DocumentChange Revert(DocumentState& state) override;
    [[nodiscard]] std::string Describe() const override;

private:
    enum class ServerStep : std::uint8_t
    {
        None,
        Set,
        Insert,
        Erase,
    };

    [[nodiscard]] DocumentChange Files() const;

    int m_number;
    GateSides m_after;
    ServerStep m_serverStep = ServerStep::None;
    std::size_t m_serverIndex = 0;
    std::optional<ServerData::ServerGate> m_serverBefore;
    std::optional<ServerData::ScriptRow> m_erased;
    std::optional<Tables::GateRecord> m_clientBefore;
};
} // namespace Client::Document
