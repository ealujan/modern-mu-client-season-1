#include "Checks/GateChecks.h"

#include "Checks/AttributeCells.h"
#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Checks/Identity.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "ServerData/ServerAttributesFile.h"
#include "ServerData/ServerMaps.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTableFile.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Checks
{
namespace
{
using ServerData::ServerGate;

constexpr Tables::GateRecord NoGate{};

struct SideGates
{
    Document::Side side = Document::Side::Server;
    std::vector<ServerGate> gates;
    // The index of the first gate with each number, as GateOf reads the server's file.
    std::map<int, std::size_t> byNumber;
};

SideGates Indexed(Document::Side side, std::vector<ServerGate> gates)
{
    SideGates indexed{side, std::move(gates), {}};
    for (std::size_t index = 0; index < indexed.gates.size(); ++index)
    {
        indexed.byNumber.try_emplace(indexed.gates[index].number, index);
    }
    return indexed;
}

int Stored(int value)
{
    return static_cast<std::uint8_t>(value);
}

// CGateC keeps every field of gate.txt in a BYTE (gs_classes.h) and GetGate (0x491500) reads those bytes.
ServerGate Stored(const ServerGate& gate)
{
    return {gate.number,     Stored(gate.flag), Stored(gate.map),    Stored(gate.x1),        Stored(gate.y1),
            Stored(gate.x2), Stored(gate.y2),   Stored(gate.target), Stored(gate.direction), Stored(gate.level)};
}

std::vector<NamedValue> Truncated(const ServerGate& gate)
{
    const std::array fields{NamedValue{"flag", gate.flag},     NamedValue{"map", gate.map},
                            NamedValue{"x1", gate.x1},         NamedValue{"y1", gate.y1},
                            NamedValue{"x2", gate.x2},         NamedValue{"y2", gate.y2},
                            NamedValue{"target", gate.target}, NamedValue{"direction", gate.direction},
                            NamedValue{"level", gate.level}};
    std::vector<NamedValue> truncated;
    std::ranges::copy_if(fields, std::back_inserter(truncated),
                         [](const NamedValue& field) { return Stored(field.value) != field.value; });
    return truncated;
}

SideGates ServerGates(const Document::DocumentState& state)
{
    std::vector<ServerGate> gates;
    std::ranges::transform(state.serverGates.Gates(), std::back_inserter(gates),
                           [](const ServerGate& gate) { return Stored(gate); });
    return Indexed(Document::Side::Server, std::move(gates));
}

SideGates ClientGates(const Document::DocumentState& state)
{
    std::vector<ServerGate> gates;
    for (std::size_t number = 0; number < state.clientGates.gates.size(); ++number)
    {
        const Tables::GateRecord& record = state.clientGates.gates[number];
        if (record != NoGate)
        {
            gates.push_back({static_cast<int>(number), record.flag, record.map, record.x1, record.y1, record.x2,
                             record.y2, record.target, record.direction, record.level});
        }
    }
    return Indexed(Document::Side::Client, std::move(gates));
}

// GetGate (0x491500): the target is the gate itself when it is 0.
const ServerGate* LandingOf(const SideGates& side, const ServerGate& gate)
{
    if (gate.target == 0)
    {
        return &gate;
    }
    const auto target = side.byNumber.find(gate.target);
    return target == side.byNumber.end() ? nullptr : &side.gates[target->second];
}

// GetGate (0x491500): [x1, x2) × [y1, y2), one column or row when its side is not positive.
template <typename Attribute> bool IsBlocked(const ServerGate& landing, Attribute attribute)
{
    const int right = landing.x2 - landing.x1 > 0 ? landing.x2 : landing.x1 + 1;
    const int bottom = landing.y2 - landing.y1 > 0 ? landing.y2 : landing.y1 + 1;
    for (int y = landing.y1; y < bottom; ++y)
    {
        for (int x = landing.x1; x < right; ++x)
        {
            if ((attribute(x, y) & LandingBlockedBits) == 0)
            {
                return false;
            }
        }
    }
    return true;
}

bool IsLandingBlocked(const Document::DocumentState& state, Document::Side side, const ServerGate& landing)
{
    if (side == Document::Side::Server)
    {
        const ServerData::ServerAttributesFile* attributes = ServerAttributesOf(state, landing.map);
        return attributes != nullptr &&
               IsBlocked(landing, [&](int x, int y) { return ServerAttribute(*attributes, x, y); });
    }
    const Data::Terrain::TerrainAttributesFile* attributes = ClientAttributesOf(state, landing.map);
    return attributes != nullptr &&
           IsBlocked(landing, [&](int x, int y) { return ClientAttribute(*attributes, x, y); });
}

std::string_view SideName(Document::Side side)
{
    return side == Document::Side::Server ? "gate.txt" : "Gate.bmd";
}

std::string GateIdentity(Document::Side side, int number, std::span<const NamedValue> values)
{
    return std::string(SideName(side)) + " gate " + std::to_string(number) + ": " + Listed(values);
}

bool IsLoaded(int map)
{
    return ServerData::ServerAttributesNumber(map).has_value();
}

void CheckSide(const Document::DocumentState& state, const SideGates& side, const SideGates& other,
               std::vector<Finding>& findings)
{
    for (const ServerGate& gate : side.gates)
    {
        const auto add = [&](std::string_view code, Severity severity, const std::string& what,
                             std::initializer_list<NamedValue> read)
        {
            findings.push_back(
                {code, severity, GatePlace{gate.number, side.side},
                 "Gate " + std::to_string(gate.number) + " of " + std::string(SideName(side.side)) + what,
                 GateIdentity(side.side, gate.number, read)});
        };
        const ServerGate* landing = LandingOf(side, gate);
        if (landing == nullptr)
        {
            add(Codes::GateTargetMissing, Severity::Error, ": no gate " + std::to_string(gate.target) + " to land on",
                {{"target", gate.target}});
        }
        if (side.side == Document::Side::Server && (!IsLoaded(gate.map) || (landing && !IsLoaded(landing->map))))
        {
            add(Codes::GateMapNotLoaded, Severity::Error,
                ": the server loads no attributes for its map or its target's",
                {{"map", gate.map}, {"target", gate.target}, {"target map", landing ? landing->map : -1}});
        }
        if (landing != nullptr && IsLandingBlocked(state, side.side, *landing))
        {
            add(Codes::GateTargetBlocked, Severity::Error, ": every cell where the player lands is blocked",
                {{"target", gate.target},
                 {"map", landing->map},
                 {"x1", landing->x1},
                 {"y1", landing->y1},
                 {"x2", landing->x2},
                 {"y2", landing->y2}});
        }
        if (!other.byNumber.contains(gate.number))
        {
            add(Codes::GateOneSide, Severity::Warning, ": the other side has no gate with its number", {});
        }
    }
}

void CheckTruncated(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    for (const ServerGate& gate : state.serverGates.Gates())
    {
        const std::vector<NamedValue> truncated = Truncated(gate);
        if (!truncated.empty())
        {
            findings.push_back({Codes::GateValueTruncated, Severity::Error,
                                GatePlace{gate.number, Document::Side::Server},
                                "Gate " + std::to_string(gate.number) +
                                    " of gate.txt: the server keeps the low byte of " + Listed(truncated),
                                GateIdentity(Document::Side::Server, gate.number, truncated)});
        }
    }
}
} // namespace

void CheckGates(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    const SideGates server = ServerGates(state);
    const SideGates client = ClientGates(state);
    CheckTruncated(state, findings);
    CheckSide(state, server, client, findings);
    CheckSide(state, client, server, findings);
}
} // namespace Client::Checks
