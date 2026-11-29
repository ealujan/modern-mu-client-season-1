#pragma once

#include "Tools/Brush.h"

#include <optional>

namespace Client::Document
{
struct DocumentState;
} // namespace Client::Document

namespace Client::ServerData
{
struct ServerGate;
} // namespace Client::ServerData

namespace Client::Tools
{
[[nodiscard]] std::optional<int> FreeGateNumber(const Document::DocumentState& state);
ToolResult PlaceGate(const Document::DocumentState& state, const ServerData::ServerGate& gate);
ToolResult MoveGate(const Document::DocumentState& state, int number, int dx, int dy);
ToolResult DeleteGate(const Document::DocumentState& state, int number);
} // namespace Client::Tools
