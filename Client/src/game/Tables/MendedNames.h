#pragma once

#include "GameApi.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"

// The installation's Item.bmd has ten names in Chinese and five English ones with a stray byte behind, and its
// Skill.bmd six names in Korean. A name goes to the screen from its record, so these get their English name there, in
// memory, when the client starts (App/SceneStartup.cpp); the tables' loader leaves them as the file has them. Only a
// name with exactly the installation's bytes changes: another file's stay as they are.
namespace Client::Tables
{
GAME_API void MendTheNames(ItemTable& items);
GAME_API void MendTheNames(SkillTable& skills);
} // namespace Client::Tables
