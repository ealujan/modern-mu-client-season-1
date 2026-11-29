#pragma once

#include "Tools/PaintAttributes.h"
#include "Tools/PaintTiles.h"
#include "Tools/Placement.h"
#include "Tools/Sculpt.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Session
{
enum class ToolKind : std::uint8_t
{
    Select,
    Sculpt,
    PaintTiles,
    PaintAttributes,
    Objects,
    Spawns,
    Gates,
};

struct Modifiers
{
    bool shift = false;
    bool ctrl = false;
};

struct SpawnSettings
{
    std::size_t section = 1;
    std::optional<int> map;
    int type = 0;
    int count = 1;
    int distance = 0;
    int direction = 0;
};

struct GateSettings
{
    int flag = 2;
    int target = 0;
    int direction = 0;
    int level = 0;
};

struct ToolSettings
{
    Tools::SculptBrush sculpt{Tools::SculptMode::Raise, 300.0f, 0.5f, 0};
    Tools::TileBrush tiles{Tools::TileLayer::Base, 0, 300.0f, 1.0f};
    Tools::AttributeBrush attributes{0x04, 0, 150.0f, Tools::AttributeSides::Both};
    Tools::Snap snap{true, 0.0f};
    std::int16_t objectType = 0;
    SpawnSettings spawn;
    GateSettings gate;
    float pickReach = 150.0f;
};
} // namespace Client::Session
