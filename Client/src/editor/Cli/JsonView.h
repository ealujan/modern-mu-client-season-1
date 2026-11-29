#pragma once

#include "Cli/ErrorCode.h"
#include "Core/Expected.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "ServerData/MonsterSetBaseFile.h"

#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The document as JSON, as muworld shows it and apply patches it (decision 8 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-3.md). A finite float is a number, any other the string "0x"
// and its eight hex digits, which reads back as those bits.
namespace Client::Cli
{
[[nodiscard]] nlohmann::json FloatView(float value);
Core::Expected<float, std::string> FloatFromView(const nlohmann::json& view);

// {"type", "position": [x, y, z], "angle": [x, y, z], "scale"}.
[[nodiscard]] nlohmann::json ObjectView(const Data::Terrain::TerrainObject& object);
Core::Expected<Data::Terrain::TerrainObject, std::string> ObjectFromView(const nlohmann::json& view);
// The world's objects in file order, empty without a .obj.
[[nodiscard]] nlohmann::json ObjectsView(const Document::World& world);

// {"type", "map", "distance", "x", "y", "direction"}, and "x2", "y2", "count" with an area.
[[nodiscard]] nlohmann::json SpawnView(const ServerData::MonsterSpawn& spawn, int arrangement);
Core::Expected<ServerData::MonsterSpawn, std::string> SpawnFromView(const nlohmann::json& view, int arrangement);
// The sections in file order, each {"arrangement", "spawns": [...]}.
[[nodiscard]] nlohmann::json SpawnsView(const ServerData::MonsterSetBaseFile& spawns);

// {"server": {...} | null, "client": {...} | null}, each with flag, map, x1, y1, x2, y2, target, direction, level.
[[nodiscard]] nlohmann::json GateView(const Document::GateSides& gate);
Core::Expected<Document::GateSides, std::string> GateFromView(const nlohmann::json& view, int number);
// Keyed by gate number, every gate on either side.
[[nodiscard]] nlohmann::json GatesView(const Document::DocumentState& state);

// {"maps", "missing": the absent files' names, "objects": count}.
[[nodiscard]] nlohmann::json WorldView(const Document::World& world);
// {"height", "tile1", "tile2", "alpha", "client", "server"}, null for an absent layer.
[[nodiscard]] nlohmann::json CellView(const Document::World& world, std::uint8_t x, std::uint8_t y);

// RFC 6901's tokens, "~1" read as '/' and "~0" as '~'; std::nullopt for "", the whole document, and for what is not a
// pointer.
[[nodiscard]] std::optional<std::vector<std::string>> PointerTokens(std::string_view pointer);
// An array index as RFC 6901 writes it: digits, no leading zero.
[[nodiscard]] std::optional<std::size_t> ArrayIndex(std::string_view token);

// The value at `tokens` below `root`, PointerNotFound when there is none.
Core::Expected<nlohmann::json, ErrorCode> Follow(const nlohmann::json& root, std::span<const std::string> tokens);

// Builds only the root the pointer names: /worlds, /worlds/<N>, /worlds/<N>/objects, /worlds/<N>/cells/<x>/<y>,
// /spawns or /gates, then follows the rest. PointerNotFound for anything else.
Core::Expected<nlohmann::json, ErrorCode> Resolve(const Document::DocumentState& state, std::string_view pointer);

// "/worlds/1/objects/17" from its tokens, escaped.
[[nodiscard]] std::string PointerOf(std::initializer_list<std::string_view> tokens);
} // namespace Client::Cli
