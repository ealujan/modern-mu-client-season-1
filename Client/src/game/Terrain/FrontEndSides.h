#pragma once

#include "Data/Terrain/TerrainObjects.h"
#include "GameApi.h"
#include "Maps/MapId.h"
#include "Terrain/WorldTerrain.h"

#include <span>

// MuRet's own retouch of the front end's two worlds for wide screens (ADR 0031 decision 9). A 16:9 screen shows past
// the 4:3 sides of the login and the character selection, where the original's designers left the set unfinished:
// a cut rock, hidden ground, the 2D background's black half. These tables finish those sides with the maps' own models
// and tiles. A 4:3 screen never shows them, and the original's files stay as they are.
namespace Client::Terrain
{
// The objects MuRet adds after the .obj's: on the login (map 55) two slabs that finish the left rock, grass at its foot
// and on the right side, and far crags behind the water; on the selection (map 54) trees and grass right of the
// temple. Other maps add none.
[[nodiscard]] GAME_API std::span<const Data::Terrain::TerrainObject> AddedObjectsOf(Maps::MapId map);

// On the login (map 55), the hidden cells right of the 4:3 edge become the lake's water and, near the camera, a shore
// that rises to the grass: visible, with the water or the shore tile and tile 255 above, each corner at its row's
// height and each cell with the mean light of the visible cells nearest to its left in its row. Then it shades the
// light again. Other maps, or a terrain without its tables, stay as they are.
GAME_API void OpenTheLoginShore(WorldTerrain& terrain, Maps::MapId map);
} // namespace Client::Terrain
