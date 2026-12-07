#include "Session/CharacterDrawHooks.h"

#include "Core/Expected.h"
#include "Monsters/Drawing/MonsterDrawing.h"

#include <cstddef>
#include <string>

namespace Client::Session
{
Core::Expected<void, std::string>
CharacterDrawHooks::DrawTheMonster(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                   Kernel::WorldState& world, std::size_t slot,
                                   const Actors::Drawing::GameCharacterPass& pass) const
{
    return Monsters::Drawing::DrawGameMonster(batch, models, world, slot, pass, m_monsters);
}
} // namespace Client::Session
