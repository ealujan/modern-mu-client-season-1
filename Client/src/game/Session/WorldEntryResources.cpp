#include "Kernel/WorldEntryResources.h"

#include "Actors/ActorsState.h"
#include "Assets/AssetsState.h"
#include "Camera/CameraState.h"
#include "Monsters/MonstersState.h"
#include "Session/ModuleStates.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/TerrainState.h"
#include "Terrain/WorldTerrain.h"

namespace Client::Kernel
{
Terrain::WorldTerrain* WritableTerrainOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->terrain.current : nullptr;
}

const Terrain::WorldTerrain& TerrainOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? resources.states->terrain.current : Terrain::EmptyTerrain();
}

Terrain::TerrainLighting* DynamicLightingOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->terrain.dynamicLight.Lighting() : nullptr;
}

Assets::FaunaModels* FaunaModelsOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->assets.fauna : nullptr;
}

Actors::ActorsState* ActorsOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->actors : nullptr;
}

Monsters::MonstersState* MonstersOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->monsters : nullptr;
}

Terrain::TerrainState* TerrainStateOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->terrain : nullptr;
}

Camera::CameraState* CameraStateOf(const WorldEntryResources& resources)
{
    return resources.states != nullptr ? &resources.states->camera : nullptr;
}
} // namespace Client::Kernel
