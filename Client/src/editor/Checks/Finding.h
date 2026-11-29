#pragma once

#include "Document/DocumentFile.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

// What a check finds and where (decision 4 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Checks
{
enum class Severity : std::uint8_t
{
    Error,
    Warning,
};

struct ObjectPlace
{
    std::uint8_t world = 0;
    std::size_t index = 0;

    friend bool operator==(const ObjectPlace&, const ObjectPlace&) = default;
};

struct SpawnPlace
{
    std::size_t section = 0;
    std::size_t index = 0;

    friend bool operator==(const SpawnPlace&, const SpawnPlace&) = default;
};

struct GatePlace
{
    int number = 0;
    Document::Side side = Document::Side::Server;

    friend bool operator==(const GatePlace&, const GatePlace&) = default;
};

struct CellPlace
{
    std::uint8_t world = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;

    friend bool operator==(const CellPlace&, const CellPlace&) = default;
};

struct FilePlace
{
    Document::DocumentFile file;

    friend bool operator==(const FilePlace&, const FilePlace&) = default;
};

using Place = std::variant<ObjectPlace, SpawnPlace, GatePlace, CellPlace, FilePlace>;

struct Finding
{
    // One of FindingCodes.h.
    std::string_view code;
    Severity severity = Severity::Error;
    Place place;
    std::string message;
    // The values its rule read, as text, never its row: a finding of the originals stays the same finding after rows
    // move or after an edit to a value the rule does not read.
    std::string identity;
};
} // namespace Client::Checks
