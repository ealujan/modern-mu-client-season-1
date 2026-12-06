#pragma once

#include "Assets/FaunaModels.h"
#include "Core/Expected.h"
#include "Maps/MapId.h"

#include <functional>
#include <string>

// What the assets own of the original's globals.
namespace Client::Assets
{
// 0x616ec0: a map's object models and their textures (0x60d5f0).
using ObjectModelLoader = std::function<Core::Expected<void, std::string>(Maps::MapId)>;

struct AssetsState
{
    // 0x5769ad8: the models a creation loads (0x612d90, 0x612270), which no map change releases.
    FaunaModels fauna;
    // Lent by the game scene, which keeps the object models, while it is entered. The map load calls it where 0x61a560
    // calls 0x616ec0 (0x61a5df), so the creations of the packets after it take the slots after the objects'. Empty, the
    // scene loads them in its next step.
    ObjectModelLoader objectModels{};
};
} // namespace Client::Assets
