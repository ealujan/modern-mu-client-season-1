#include "Sound/MapEnvironment.h"

#include "Audio/Environment.h"
#include "Maps/MapId.h"

namespace Client::Sound
{
Audio::Environment MapEnvironment(Maps::MapId map)
{
    if (map == Maps::DungeonMap || map == Maps::LostTowerMap)
        return Audio::Environment::Cave;
    if (map == Maps::AtlansMap)
        return Audio::Environment::Underwater;
    return Audio::Environment::Open;
}
} // namespace Client::Sound
