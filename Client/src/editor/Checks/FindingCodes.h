#pragma once

#include <string_view>

// The checks' codes, as muworld prints them (docs/superpowers/plans/2026-11-28-world-editor-stage-3.md, Task 5).
namespace Client::Checks::Codes
{
inline constexpr std::string_view ObjectModelMissing = "OBJECT_MODEL_MISSING";
inline constexpr std::string_view ObjectOutsideGrid = "OBJECT_OUTSIDE_GRID";
inline constexpr std::string_view TooManyObjects = "TOO_MANY_OBJECTS";
inline constexpr std::string_view SpawnTypeUnknown = "SPAWN_TYPE_UNKNOWN";
inline constexpr std::string_view SpawnMapNotLoaded = "SPAWN_MAP_NOT_LOADED";
inline constexpr std::string_view SpawnValueTruncated = "SPAWN_VALUE_TRUNCATED";
inline constexpr std::string_view SpawnAreaBlocked = "SPAWN_AREA_BLOCKED";
inline constexpr std::string_view TooManySpawns = "TOO_MANY_SPAWNS";
inline constexpr std::string_view GateTargetMissing = "GATE_TARGET_MISSING";
inline constexpr std::string_view GateMapNotLoaded = "GATE_MAP_NOT_LOADED";
inline constexpr std::string_view GateTargetBlocked = "GATE_TARGET_BLOCKED";
inline constexpr std::string_view GateOneSide = "GATE_ONE_SIDE";
inline constexpr std::string_view GateValueTruncated = "GATE_VALUE_TRUNCATED";
inline constexpr std::string_view AttributeSidesDiffer = "ATTRIBUTE_SIDES_DIFFER";
inline constexpr std::string_view DataErrorCell = "DATA_ERROR_CELL";
inline constexpr std::string_view FileNotWrittenAsRead = "FILE_NOT_WRITTEN_AS_READ";
} // namespace Client::Checks::Codes
