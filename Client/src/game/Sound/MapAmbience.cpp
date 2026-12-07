#include "Sound/MapAmbience.h"

#include "Audio/SoundId.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"

#include <optional>

namespace Client::Sound
{
namespace
{
constexpr Audio::SoundId Wind{0}, Rain{1}, Forest{2}, Dungeon{3}, Tower{5}, Atlans{6}, Tarkan{7}, Icarus{0x14};

void PlayTheMapAmbience(Kernel::WorldState& world, Crt::CrtRandom& random, Maps::MapId map, bool raining)
{
    const auto loop = [&world](Audio::SoundId id) { world.RequestSound(id, std::nullopt, true); };
    switch (Maps::Number(map))
    {
    case Maps::Number(Maps::LorenciaMap):
        if (world.HeroCellLayer() == 4)
        {
            world.StopSound(Wind, true);
            world.StopSound(Rain, true);
        }
        else
        {
            loop(Wind);
            if (raining)
                loop(Rain);
        }
        break;
    case Maps::Number(Maps::DungeonMap):
        loop(Dungeon);
        break;
    case Maps::Number(Maps::DeviasMap):
        if (world.HeroCellLayer() == 3 || world.HeroCellLayer() >= 10)
            world.StopSound(Wind, true);
        else
            loop(Wind);
        break;
    case Maps::Number(Maps::NoriaMap):
        loop(Wind);
        if (random.Next() % 512 == 0)
            world.RequestSound(Forest);
        break;
    case Maps::Number(Maps::LostTowerMap):
        loop(Tower);
        break;
    case Maps::Number(Maps::AtlansMap):
        loop(Atlans);
        break;
    case Maps::Number(Maps::TarkanMap):
        loop(Tarkan);
        break;
    case Maps::Number(Maps::IcarusMap):
        loop(Icarus);
        if (random.Next() % 100 != 0)
            random.Discard(1);
        break;
    default:
        break;
    }
}

void StopTheOtherAmbience(Kernel::WorldState& world, Maps::MapId map)
{
    if (map != Maps::LorenciaMap && map != Maps::DeviasMap && map != Maps::NoriaMap)
        world.StopSound(Wind, true);
    if (map != Maps::LorenciaMap && map != Maps::DevilSquareMap)
        world.StopSound(Rain, true);
    if (map != Maps::DungeonMap)
        world.StopSound(Dungeon, true);
    if (map != Maps::NoriaMap)
        world.StopSound(Forest, true);
    if (map != Maps::LostTowerMap)
        world.StopSound(Tower, true);
    if (map != Maps::AtlansMap)
        world.StopSound(Atlans, true);
    if (map != Maps::TarkanMap)
        world.StopSound(Tarkan, true);
    if (map != Maps::IcarusMap)
        world.StopSound(Icarus, true);
}
} // namespace

void StepTheMapAmbience(Kernel::WorldState& world, Crt::CrtRandom& random, bool raining)
{
    const Maps::MapId map = world.CurrentMap();
    PlayTheMapAmbience(world, random, map, raining);
    StopTheOtherAmbience(world, map);
}
} // namespace Client::Sound
